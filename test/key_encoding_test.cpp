//
// Created by crizz on 18.11.26.
//

/**
* Copyright (c) 2026 cR!zZ.
 * All rights reserved.
 *
 * This project is not licensed for redistribution or commercial use.
 *
 */

#include <gtest/gtest.h>
#include "open_bloomrf/access/encoded_key.hpp"

namespace {
    using open_bloomrf::EncodedKey;
    using open_bloomrf::StringKeyEncoder;


    TEST(EncodedKeysTest, UnsignedInt64Type) {
        constexpr std::uint64_t key = 12345678;
        const EncodedKey encoded_key(key);
        EXPECT_EQ(encoded_key.key(), key);
    }

    TEST(EncodedKeysTest, SignedInt64Type) {
        constexpr std::uint64_t sign = 1ULL << 63;
        const std::int64_t lkey = -12345678;
        const std::int64_t zkey = 0;
        const std::int64_t rkey = 12345678;
        const EncodedKey encoded_lkey(lkey);
        const EncodedKey encoded_rkey(rkey);
        const EncodedKey encoded_zkey(zkey);
        EXPECT_LT(encoded_lkey.key(), encoded_zkey.key());
        EXPECT_LT(encoded_zkey.key(), encoded_rkey.key());
        EXPECT_EQ(encoded_zkey.key(), sign);
        EXPECT_EQ(encoded_rkey.key(), rkey | sign);
        EXPECT_EQ(encoded_lkey.key(), lkey ^ sign);
    }

    TEST(EncodedKeysTest, Float64Type) {
        const double lkey = -1.2345678;
        const std::float64_t rkey = 1.2345678;
        const std::float64_t r1key = 1.23456780000000025;
        const std::float64_t nan = NAN;
        const std::float64_t z1key = -0.0;
        const std::float64_t z2key = 0.0;

        const EncodedKey encoded_lkey(static_cast<std::float64_t>(lkey));
        const EncodedKey encoded_rkey(rkey);
        const EncodedKey encoded_r1key(r1key);
        const EncodedKey encoded_z1key(z1key);
        const EncodedKey encoded_z2key(z2key);
        const EncodedKey encoded_nankey(nan);
        EXPECT_LT(encoded_lkey.key(), encoded_z1key.key());
        EXPECT_LT(encoded_lkey.key(), encoded_z2key.key());
        EXPECT_LT(encoded_z1key.key(), encoded_z2key.key());
        EXPECT_LT(encoded_lkey.key(), encoded_rkey.key());
        EXPECT_LE(encoded_rkey.key(), encoded_r1key.key());
        EXPECT_EQ(encoded_nankey.key(), ~0ULL);
    }

    TEST(EncodedKeysTest, TupleType) {
        const std::tuple<std::uint32_t, std::uint32_t> ltuple = {25, 38};
        const std::tuple<std::uint32_t, std::uint32_t> l1tuple = {25, 39};
        const std::tuple<std::uint32_t, std::uint32_t> rtuple = {26, 38};
        const EncodedKey encoded_ltuple(ltuple);
        const EncodedKey encoded_l1tuple(l1tuple);
        const EncodedKey encoded_rtuple(rtuple);
        EXPECT_LT(encoded_ltuple.key(), encoded_l1tuple.key());
        EXPECT_LT(encoded_ltuple.key(), encoded_rtuple.key());
        EXPECT_LT(encoded_l1tuple.key(), encoded_rtuple.key());
        EXPECT_EQ(encoded_ltuple.key() & 0xFFFFFFFF00000000, encoded_l1tuple.key() & 0xFFFFFFFF00000000);
        EXPECT_EQ(encoded_ltuple.key() & 0x00000000FFFFFFFF, encoded_rtuple.key() & 0x00000000FFFFFFFF);
    }

    TEST(EncodedKeysTest, StringType) {
        const std::string tiny1 = "t";
        const std::string tiny2 = "ta";
        const std::string tiny3 = "z";
        const std::string exact = "eight888";
        const std::string crop1 = "eight8888";
        const std::string crop2 = "eight8889";
        const std::string verylong = "Lorem ipsum dolor sit amet, consetetur sadipscing elitr, sed diam nonumy eirmod tempor invidunt ut labore et dolore magna aliquyam erat, sed diam voluptua. At vero eos et accusam et justo duo dolores et ea rebum. Stet clita kasd gubergren, no sea takimata sanctus est Lorem ipsum dolor sit amet. Lorem ipsum dolor sit amet, consetetur sadipscing elitr, sed diam nonumy eirmod tempor invidunt ut labore et dolore magna aliquyam erat, sed diam voluptua. At vero eos et accusam et justo duo dolores et ea rebum. Stet clita kasd gubergren, no sea takimata sanctus est Lorem ipsum dolor skt amet.";
        const std::string verylongl = "lorEm ipsum dolor sit amet, consetetur saDipscing elitR, sed diam nonumy eirmod tempor invidunt ut labore et dolore magna aliquyam erat, sed diam voluptua. At vero eos et accusam et justo duo dolores et ea rebum. Stet clita kasd gubergren, no sea takimata sanctus est Lorem ipsum dolor sit amet. Lorem ipsum dolor sit amet, consetetur sadipscing elitr, sed diam nonumy eirmod tempor invidunt ut labore et dolore magna aliquyam erat, sed diam voluptua. At vero eos et accusam et justo duo dolores et ea rebum. Stet clita kasd gubergren, no sea takimata sanctus est Lorem ipsum dolor skt amet.";
        const StringKeyEncoder string_encoder(16);
        const EncodedKey encoded_tiny1 = string_encoder.encode(tiny1);
        const EncodedKey encoded_tiny2 = string_encoder.encode(tiny2);
        const EncodedKey encoded_tiny3 = string_encoder.encode(tiny3);
        const EncodedKey encoded_exact = string_encoder.encode(exact);
        const EncodedKey encoded_crop1 = string_encoder.encode(crop1);
        const EncodedKey encoded_crop2 = string_encoder.encode(crop2);
        const EncodedKey encoded_verylong = string_encoder.encode(verylong);
        const EncodedKey encoded_verylongl = string_encoder.encode(verylongl);

        EXPECT_LT(encoded_tiny1.key(), encoded_tiny2.key());
        EXPECT_LT(encoded_tiny1.key(), encoded_tiny3.key());
        EXPECT_LT(encoded_exact.key(), encoded_tiny2.key());

        EXPECT_NE(encoded_exact.key(), encoded_crop1.key());
        EXPECT_NE(encoded_crop2.key(), encoded_crop1.key());

        EXPECT_LT(encoded_crop2.key(), encoded_tiny3.key());
        EXPECT_LT(encoded_verylong.key(), encoded_tiny2.key());

        EXPECT_LT(encoded_crop2.key(), encoded_verylong.key());
        EXPECT_EQ(encoded_verylong.key(), encoded_verylongl.key());

    }

}