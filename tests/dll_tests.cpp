// SPDX-License-Identifier: GPL-3.0-only
#include "minimap.h"
#include <gtest/gtest.h>
#include <algorithm>

#include <limits>
#include <memory>
#include <vector>

namespace {
using Bytes = std::vector<unsigned char>;
using Handle = std::unique_ptr<MM_Map, decltype(&mm_destroy)>;

Bytes oneArea() {
    Bytes data;
    auto put=[&](auto field){
        auto p=reinterpret_cast<const unsigned char*>(&field);
        data.insert(data.end(),p,p+sizeof(field));
    };
    put(0xfeedfaceu); put(16u); put(14u); put(0u);
    data.resize(data.size()+7); // analyzed, places, unnamed, name, strings
    put(1u); put(1u); put(0u);
    for(float f:{-100.f,-100.f,0.f,100.f,100.f,0.f,0.f,0.f}) put(f);
    // Neighbors, hiding, encounters, place, ladders, times/lights, spawn,
    // attributes, visibility, inheritance and global ladder count.
    data.resize(data.size()+16+1+4+2+8+24+4+2+4+4+4);
    return data;
}

TEST(MinimapDLL, RejectsInvalidInputAndKeepsError) {
    EXPECT_EQ(mm_version(),MM_ABI_VERSION);
    EXPECT_EQ(mm_create(nullptr,32),nullptr);
    EXPECT_EQ(mm_step(nullptr),MM_INVALID);
    mm_destroy(nullptr);
    Bytes bytes(32);
    Handle handle(mm_create(bytes.data(),32),mm_destroy);
    ASSERT_TRUE(handle);
    EXPECT_EQ(mm_step(handle.get()),MM_BAD_NAV);
    EXPECT_EQ(mm_step(handle.get()),MM_BAD_NAV);
}

TEST(MinimapDLL, CopiesNavAndHonorsBufferBoundsAndMarkers) {
    auto nav=oneArea();
    Handle h(mm_create(nav.data(),uint32_t(nav.size())),mm_destroy);
    ASSERT_TRUE(h);
    std::fill(nav.begin(),nav.end(),0);
    MM_View view{{},90,400,MM_ROUND|MM_ROUTE,100,0,nullptr};
    Bytes output(128*128*4,91);
    auto draw=[&](){return mm_render(h.get(),&view,128,output.data(),uint32_t(output.size()));};
    EXPECT_EQ(draw(),MM_LOADING);
    ASSERT_EQ(mm_step(h.get()),MM_READY);
    EXPECT_EQ(mm_render(h.get(),&view,128,output.data(),uint32_t(output.size()-1)),MM_INVALID);
    EXPECT_EQ(output[0],91);
    ASSERT_EQ(draw(),MM_READY);
    EXPECT_EQ(output[3],0);
    EXPECT_EQ(output[4*(64*128+64)+3],255);
    auto original=output;
    MM_Mate mate{{200,0,130},1,1};
    view.mate_count=1;
    EXPECT_EQ(draw(),MM_INVALID);
    view.mates=&mate;
    ASSERT_EQ(draw(),MM_READY);
    EXPECT_NE(output,original);
    EXPECT_EQ(output[4*(64*128+95)],248);
    view.flags|=MM_OVERVIEW;
    ASSERT_EQ(draw(),MM_READY);
    EXPECT_NE(output[3],0);
}

TEST(MinimapDLL, ChecksViewAndOutputBounds) {
    auto nav = oneArea();
    Handle h(mm_create(nav.data(), uint32_t(nav.size())), mm_destroy);
    ASSERT_TRUE(h);
    ASSERT_EQ(mm_step(h.get()), MM_READY);
    MM_View view{{}, 0, 400, MM_ROTATE, 100, 0, nullptr};
    Bytes pixels(64 * 64 * 4 + 2, 91);
    auto draw = [&](uint32_t side) {
        return mm_render(h.get(), &view, side, pixels.data() + 1, 64 * 64 * 4);
    };
    EXPECT_EQ(draw(63), MM_INVALID);
    EXPECT_EQ(draw(2049), MM_INVALID);
    view.yaw_degrees = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(draw(64), MM_INVALID);
    view.yaw_degrees = 180;
    view.mate_count = 33;
    EXPECT_EQ(draw(64), MM_INVALID);
    view.mate_count = 0;
    EXPECT_EQ(draw(64), MM_READY);
    EXPECT_EQ(pixels.front(), 91);
    EXPECT_EQ(pixels.back(), 91);
}
}
