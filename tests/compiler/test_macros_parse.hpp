#pragma once

// The syntactic macros, split out of "test_macros.hpp" because they are the only thing that needs the parser, and few test
// files use them. Importing them from the shared header made every semantic test build the parser as well.
#include <spp/parse/macros.hpp>
#include "test_macros.hpp"
#include "test_print.hpp"

import spp.parse.parser_spp;
import spp.parse.errors.parser_error;

#define INJECT_CODE(code, method) \
    spp::parse::ParserSpp((code)).method()

// It parses, prints as it was written, and as a comp value would have a key no other source has.
#define SPP_TEST_SHOULD_PASS_SYNTACTIC(name, code)                  \
    TEST(SppParser, name) {                                         \
        for (auto const &problem : spp_test::PrintProblems(code)) { \
            ADD_FAILURE() << problem;                               \
        }                                                           \
        for (auto const &problem : spp_test::KeyProblems(code)) {   \
            ADD_FAILURE() << problem;                               \
        }                                                           \
    }

#define SPP_TEST_SHOULD_FAIL_SYNTACTIC(name, code)                                  \
    TEST(SppParser, name) {                                                         \
        EXPECT_THROW(INJECT_CODE(code, Parse), spp::parse::errors::SppSyntaxError); \
    }
