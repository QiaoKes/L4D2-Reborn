// SPDX-License-Identifier: GPL-3.0-only
#include "minimap.h"
#include "minimap/map.h"
#include <memory>

struct MM_Map {
    minimap::Map data;
    int status = MM_LOADING;
};

uint32_t mm_version() { return MM_ABI_VERSION; }

MM_Map* mm_create(const void* nav, uint32_t size) {
    if (!nav || size < 32 || size > minimap::nav::MaxBytes) return nullptr;
    try {
        auto handle = std::make_unique<MM_Map>();
        auto bytes = static_cast<const unsigned char*>(nav);
        handle->data.bytes.assign(bytes, bytes + size);
        return handle.release();
    } catch (...) { return nullptr; }
}

void mm_destroy(MM_Map* handle) { delete handle; }

int mm_step(MM_Map* handle) {
    if (!handle) return MM_INVALID;
    if (handle->status != MM_LOADING) return handle->status;
    try {
        auto& map = handle->data;
        if (map.Advance()) handle->status = MM_READY;
        else if (map.state == minimap::Map::Result::Failed) handle->status = MM_BAD_NAV;
    } catch (...) { handle->status = MM_NO_MEMORY; }
    return handle->status;
}

namespace {
using namespace minimap;
bool valid(MM_Point p) {
    return std::abs(p.x)<=1e6f && std::abs(p.y)<=1e6f && std::abs(p.z)<=1e6f;
}

struct Point { float x,y; };
constexpr uint32_t gold=0xff59d0ff, ink=0xff150f08, white=0xfffffcf8;
struct Canvas {
    int n;
    unsigned char* bytes;
    bool round;
    float radius;
    bool inside(int x,int y) const {
        if (x<0 || x>=n || y<0 || y>=n) return false;
        float dx=x-radius,dy=y-radius;
        return !round || dx*dx+dy*dy<=radius*radius;
    }
    void put(int x,int y,uint32_t c) {
        auto p=bytes+4*(y*n+x);
        for (int i=0;i<4;++i) p[i]=static_cast<unsigned char>(c>>(8*i));
    }
    void disk(Point a,int r,uint32_t c) {
        int x=int(std::round(a.x)),y=int(std::round(a.y));
        for(int i=-r;i<=r;++i) for(int j=-r;j<=r;++j)
            if(i*i+j*j<=r*r && inside(x+i,y+j)) put(x+i,y+j,c);
    }
    void line(Point a,Point b,uint32_t c) {
        // Clip before stepping so off-screen NAV links have bounded cost.
        float lo=0,hi=1,dx=b.x-a.x,dy=b.y-a.y;
        auto clip=[&](float start,float delta){
            if(delta==0) return start>=0 && start<=n-1;
            float u=-start/delta,v=(n-1-start)/delta;
            lo=std::max(lo,std::min(u,v));
            hi=std::min(hi,std::max(u,v));
            return lo<=hi;
        };
        if(!clip(a.x,dx)||!clip(a.y,dy)) return;
        int steps=std::clamp(int(std::ceil((hi-lo)*std::max(std::abs(dx),std::abs(dy)))),1,n);
        for(int i=0;i<=steps;++i){
            float t=lo+(hi-lo)*i/steps;
            disk({a.x+t*dx,a.y+t*dy},1,c);
        }
    }
    void arrow(Point p,float angle,int size,uint32_t color) {
        float x=std::sin(angle),y=-std::cos(angle);
        for(int k=-size;k<=size;++k){
            float w=(size-k)*.4f;
            Point a{p.x+k*x,p.y+k*y};
            line({a.x-y*w,a.y+x*w},{a.x+y*w,a.y-x*w},color);
        }
    }
};

void render(Map& m,const MM_View& v,Canvas out) {
    Vec pos{v.player.x,v.player.y,v.player.z};
    float z=m.floor.Update(m.mesh,pos);
    bool full=v.flags&MM_OVERVIEW;
    if(full || (v.flags&MM_ROUTE)) m.Navigate(pos);
    if(full) m.Overview(z);
    Vec focus=full?m.midpoint:Vec{pos.x,pos.y,z};
    float range=full?m.extent:v.range, r=out.radius;
    auto& tile=full?m.overview:m.tile;
    tile.Update(m.mesh,focus,full?m.AtlasRadius():range,full);
    float yaw=v.yaw_degrees*(Map::north/90.f);
    float angle=full?m.heading:((v.flags&MM_ROTATE)?yaw:Map::north);
    float sn=std::sin(angle),cs=std::cos(angle);
    auto project=[&](float x,float y)->Point{
        float dx=(x-focus.x)*r/range,dy=(y-focus.y)*r/range;
        return {r+sn*dx-cs*dy,r-cs*dx-sn*dy};
    };
    const float u=tile.U(focus.x),w=tile.V(focus.y),scale=range/(4*tile.range*r);
    auto sample=[](float t){return std::clamp(int(t*Tile::side),0,Tile::side-1);};
    for(int y=0;y<out.n;++y) for(int x=0;x<out.n;++x){
        if(!out.inside(x,y)){out.put(x,y,0);continue;}
        float a=(x-r)*scale,b=(y-r)*scale;
        int col=sample(u+sn*a-cs*b),row=sample(w+cs*a+sn*b);
        uint32_t c=tile.pixels[row*Tile::side+col];
        out.put(x,y,(c&0xffffff)|(((c>>24)*v.opacity/100)<<24));
    }
    Point player=project(pos.x,pos.y);
    if(v.flags&MM_ROUTE){
        m.line.Update(m.mesh,m.route);
        Point prev=player;
        for(unsigned i=0;i<m.line.count;++i){
            auto p=m.line.points[i];
            Point next=project(p.x,p.y);
            out.line(prev,next,gold);
            prev=next;
        }
        if(full && m.line.count){out.disk(prev,6,gold);out.disk(prev,3,ink);}
    }
    if(full) out.arrow({r-cs*(r-9),r-sn*(r-9)},angle-Map::north,5,0xff4b60ff);
    constexpr uint32_t colors[]={0xffffd34a,0xff9ff474,0xff5c94ff,0xffff99d3};
    for(unsigned i=0;i<v.mate_count;++i){
        const auto& mate=v.mates[i];
        auto p=project(mate.position.x,mate.position.y);
        if(!out.inside(int(std::round(p.x)),int(std::round(p.y)))) continue;
        uint32_t color=colors[mate.index%4];
        out.disk(p,6,ink);
        out.disk(p,5,mate.down?0xff2c31c9:color);
        if(mate.down){
            out.line({p.x-3,p.y},{p.x+3,p.y},white);
            out.line({p.x,p.y-3},{p.x,p.y+3},white);
        }
        float dz=mate.position.z-z;
        if(std::abs(dz)>80) out.arrow({p.x,p.y+(dz>0?-11:11)},dz>0?0:2*Map::north,3,color);
    }
    int size=std::clamp(out.n/32,4,14);
    out.arrow(player,angle-yaw,size+2,ink);
    out.arrow(player,angle-yaw,size,white);
}
}

int mm_render(MM_Map* handle,const MM_View* view,uint32_t side,void* rgba,uint32_t capacity) {
    if(!handle || !view || !rgba || side<64 || side>2048 || capacity<side*side*4 ||
       !valid(view->player) || !std::isfinite(view->yaw_degrees) ||
       !(view->range>=400 && view->range<=4000) || view->opacity>100 ||
       (view->flags & ~15u) || view->mate_count>32 || (view->mate_count && !view->mates))
        return MM_INVALID;
    for(unsigned i=0;i<view->mate_count;++i)
        if(!valid(view->mates[i].position)) return MM_INVALID;
    if(handle->status!=MM_READY) return handle->status;
    try {
        bool round=(view->flags & MM_ROUND) && !(view->flags & MM_OVERVIEW);
        render(handle->data,*view,{int(side),static_cast<unsigned char*>(rgba),round,(side-1)*.5f});
        return MM_READY;
    } catch (...) { return handle->status=MM_NO_MEMORY; }
}
