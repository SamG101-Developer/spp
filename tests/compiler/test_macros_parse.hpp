#pragma once

// The syntactic macros, split out of "test_macros.hpp" because they are the only thing that needs the parser, and few test
// files use them. Importing them from the shared header made every semantic test build the parser as well.
#include <spp/parse/macros.hpp>
#include "test_macros.hpp"

import spp.parse.parser_spp;
import spp.parse.errors.parser_error;

#define INJECT_CODE(code, method) \
    spp::parse::ParserSpp((code)).method()

#define SPP_TEST_SHOULD_PASS_SYNTACTIC(name, code) \
    TEST(SppParser, name) {                        \
        auto ast = INJECT_CODE(code, Parse);       \
    }

#define SPP_TEST_SHOULD_FAIL_SYNTACTIC(name, code)                                  \
    TEST(SppParser, name) {                                                         \
        EXPECT_THROW(INJECT_CODE(code, Parse), spp::parse::errors::SppSyntaxError); \
    }
