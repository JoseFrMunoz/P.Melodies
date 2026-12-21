// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.
//
// The test suite itself: ctest on Windows could not find a test whose name had a non-ASCII
// character (a Unicode minus sign, 2026-12-21), so it reported it as failed without running it.

#include <catch2/catch_test_case_info.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/interfaces/catch_interfaces_registry_hub.hpp>
#include <catch2/interfaces/catch_interfaces_testcase.hpp>

TEST_CASE ("Every test name is plain ASCII, so ctest finds it on Windows", "[suite][phase3]")
{
    const auto& tests = Catch::getRegistryHub().getTestCaseRegistry().getAllTests();
    REQUIRE (tests.size() > 100);
    for (const auto& test : tests)
    {
        const auto& name = test.getTestCaseInfo().name;
        INFO (name);
        bool ascii = true;
        for (const auto c : name)
            ascii = ascii && static_cast<unsigned char> (c) < 0x80;
        CHECK (ascii);
    }
}
