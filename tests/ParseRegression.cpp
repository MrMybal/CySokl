// CySokl - ParseRegression.cpp
// parseInteger, parseUnsigned, parseNumber, parseBool and the ASCII helpers.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "TestHarness.h"

#include "cysokl/text/Parse.h"

#include <limits>

using namespace cysokl;

// The helpers work at compile time.
static_assert(toLowerAscii('Q') == 'q' && toLowerAscii('q') == 'q' && toLowerAscii('1') == '1');
static_assert(toUpperAscii('q') == 'Q' && toUpperAscii('[') == '[');
static_assert(trim("  \t value \r\n") == "value");
static_assert(trim("   ").empty() && trim("").empty());
static_assert(trimLeft("  a ") == "a " && trimRight("  a ") == "  a");
static_assert(equalsIgnoreCase("TickRate", "tickrate") && !equalsIgnoreCase("TickRate", "TickRat"));
static_assert(compareIgnoreCase("alpha", "ALPHA") == 0 && compareIgnoreCase("a", "B") < 0 &&
              compareIgnoreCase("b", "A") > 0 && compareIgnoreCase("ab", "abc") < 0);
static_assert(startsWithIgnoreCase("Engine.TickRate", "engine.") && !startsWithIgnoreCase("En", "Engine"));
static_assert(findIgnoreCase("r.ShadowQuality", "shadow") == 2 && findIgnoreCase("abc", "x") == std::string_view::npos);

CYSOKL_TEST(Parse_AsciiHelpers) {
    // Only A-Z is folded: bytes of UTF-8 sequences are left alone.
    CHECK(!equalsIgnoreCase("\xC3\x89", "\xC3\xA9")); // É and é
    CHECK(equalsIgnoreCase("", ""));
    CHECK_EQ(findIgnoreCase("abc", ""), usize(0));
    CHECK_EQ(findIgnoreCase("", "a"), std::string_view::npos);
    CHECK(isBlankAscii(' ') && isBlankAscii('\t') && !isBlankAscii('a') && !isBlankAscii('\0'));
    CHECK(isDigitAscii('0') && isDigitAscii('9') && !isDigitAscii('a'));
    // Sorting with compareIgnoreCase puts names in dictionary order whatever their case.
    CHECK(compareIgnoreCase("engine.MaxFps", "Engine.tickRate") < 0);
}

CYSOKL_TEST(Parse_Integers) {
    CHECK_EQ(parseInteger("0").value(), i64(0));
    CHECK_EQ(parseInteger("1000").value(), i64(1000));
    CHECK_EQ(parseInteger("-5").value(), i64(-5));
    CHECK_EQ(parseInteger("+7").value(), i64(7));
    CHECK_EQ(parseInteger("  42\t").value(), i64(42));
    CHECK_EQ(parseInteger("007").value(), i64(7));
    CHECK_EQ(parseInteger("-0").value(), i64(0));
    CHECK_EQ(parseInteger("0x1F").value(), i64(31));
    CHECK_EQ(parseInteger("0XfF").value(), i64(255));
    CHECK_EQ(parseInteger("-0x10").value(), i64(-16));

    // The two ends of the range, and one past each.
    CHECK_EQ(parseInteger("9223372036854775807").value(), std::numeric_limits<i64>::max());
    CHECK_EQ(parseInteger("-9223372036854775808").value(), std::numeric_limits<i64>::min());
    CHECK_EQ(parseInteger("0x7FFFFFFFFFFFFFFF").value(), std::numeric_limits<i64>::max());
    CHECK(parseInteger("9223372036854775808").code() == ErrorCode::OutOfRange);
    CHECK(parseInteger("-9223372036854775809").code() == ErrorCode::OutOfRange);
    CHECK(parseInteger("99999999999999999999999999").code() == ErrorCode::OutOfRange);
    CHECK(parseInteger("0x8000000000000000").code() == ErrorCode::OutOfRange);
    CHECK(parseInteger("0x10000000000000000").code() == ErrorCode::OutOfRange);

    // What is not an integer.
    const char* bad[] = {"", " ", "-", "+", "abc", "12x", "x12", "1 2", "1.0", "1e3", "0x", "0xG", "--1", "+-1",
                         "1-", "١٢"};
    for (const char* text : bad) {
        CHECK(parseInteger(text).code() == ErrorCode::InvalidData);
    }
    // Too long and wrong: wrong wins, the text is not a number at all.
    CHECK(parseInteger("99999999999999999999999999x").code() == ErrorCode::InvalidData);
}

CYSOKL_TEST(Parse_Unsigned) {
    CHECK_EQ(parseUnsigned("0").value(), u64(0));
    CHECK_EQ(parseUnsigned(" 18446744073709551615 ").value(), std::numeric_limits<u64>::max());
    CHECK_EQ(parseUnsigned("0xFFFFFFFFFFFFFFFF").value(), std::numeric_limits<u64>::max());
    CHECK(parseUnsigned("18446744073709551616").code() == ErrorCode::OutOfRange);
    CHECK(parseUnsigned("-1").code() == ErrorCode::InvalidData);
    CHECK(parseUnsigned("+1").code() == ErrorCode::InvalidData);
    CHECK(parseUnsigned("").code() == ErrorCode::InvalidData);
}

CYSOKL_TEST(Parse_Numbers) {
    CHECK_EQ(parseNumber("0").value(), 0.0);
    CHECK_EQ(parseNumber("3").value(), 3.0);
    CHECK_EQ(parseNumber("-1.5").value(), -1.5);
    CHECK_EQ(parseNumber("+2.25").value(), 2.25);
    CHECK_EQ(parseNumber(".25").value(), 0.25);
    CHECK_EQ(parseNumber("5.").value(), 5.0);
    CHECK_EQ(parseNumber("1e3").value(), 1000.0);
    CHECK_EQ(parseNumber("1E-3").value(), 0.001);
    CHECK_EQ(parseNumber("2.5e+2").value(), 250.0);
    CHECK_EQ(parseNumber("  0.1 ").value(), 0.1); // the nearest double, as the compiler reads it
    CHECK_EQ(parseNumber("16.666666666666668").value(), 16.666666666666668);
    CHECK_EQ(parseNumber("1.7976931348623157e308").value(), std::numeric_limits<f64>::max());
    CHECK_EQ(parseNumber("-0.0").value(), 0.0);

    const char* bad[] = {"", " ", ".", "-", "+", "e5", "1e", "1e+", "1.2.3", "1,5", "abc", "1x", "0x10", "inf",
                         "nan", "-inf", "infinity", "1 2", "--1", "1e5.5"};
    for (const char* text : bad) {
        CHECK(parseNumber(text).code() == ErrorCode::InvalidData);
    }
    CHECK(parseNumber("1e999").code() == ErrorCode::OutOfRange);
    CHECK(parseNumber("-1e999").code() == ErrorCode::OutOfRange);
}

CYSOKL_TEST(Parse_Booleans) {
    const char* yes[] = {"true", "True", "TRUE", "yes", "Yes", "on", "ON", "1", " true "};
    for (const char* text : yes) {
        const Result<bool> parsed = parseBool(text);
        CHECK(parsed.ok() && parsed.value());
    }
    const char* no[] = {"false", "False", "no", "NO", "off", "Off", "0", "\t0\n"};
    for (const char* text : no) {
        const Result<bool> parsed = parseBool(text);
        CHECK(parsed.ok() && !parsed.value());
    }
    const char* bad[] = {"", "2", "-1", "t", "y", "enabled", "truee", "01", "o n"};
    for (const char* text : bad) {
        CHECK(parseBool(text).code() == ErrorCode::InvalidData);
    }
}

int main(int argc, char** argv) { return cysokl::test::runAll("parse", argc, argv); }
