// BigNum (math/BigNum.h): arithmetic past 1e308, parsing, geometric series for idle-game
// prices, and the number / duration text of fmt.number and fmt.duration.
#include <doctest/doctest.h>
#include "math/BigNum.h"
#include <cmath>
#include <limits>

using namespace sd;

namespace {
BigNum B(const char* s) { return BigNum::parse(s).value(); }
bool near(const BigNum& a, const BigNum& b, double rel = 1e-12) {
    if (a == b) return true;
    const BigNum diff = (a - b).abs();
    return diff <= std::max(a.abs(), b.abs()) * rel;
}
} // namespace

TEST_SUITE("bignum") {

TEST_CASE("plain values behave exactly like doubles") {
    CHECK((BigNum(1234) + 1) == BigNum(1235));
    CHECK((BigNum(0.1) + 0.2).toDouble() == 0.1 + 0.2);
    CHECK((BigNum(7) * 6).toDouble() == 42.0);
    CHECK((BigNum(1) / 3).toDouble() == 1.0 / 3.0);
    CHECK(BigNum(1234).mantissa() == doctest::Approx(1.234));
    CHECK(BigNum(1234).exponent() == 3.0);
    CHECK(BigNum(-0.05).mantissa() == doctest::Approx(-5.0));
    CHECK(BigNum(-0.05).exponent() == -2.0);
    CHECK(BigNum(0).isZero());
    CHECK(BigNum(0).mantissa() == 0.0);
    CHECK(BigNum(0).exponent() == 0.0);
    CHECK(BigNum(5).toString() == "5");
    CHECK(BigNum(0.5).toString() == "0.5");
    CHECK(BigNum(-2.25).toString() == "-2.25");
    CHECK(BigNum(1e20).toString() == "1e+20");
}

TEST_CASE("values past 1e308 and below 1e-308") {
    const BigNum a = B("1e300") * B("1e300");
    CHECK(a.exponent() == 600.0);
    CHECK(a.mantissa() == doctest::Approx(1.0));
    CHECK(a.log10() == doctest::Approx(600.0));
    CHECK(std::isinf(a.toDouble()));
    CHECK(a > B("9.99e599"));
    CHECK(a < B("1.01e600"));
    const BigNum tiny = BigNum(1) / a;
    CHECK(tiny.exponent() == -600.0);
    CHECK(tiny.toDouble() == 0.0);
    CHECK(tiny > BigNum(0));
    CHECK((a / a) == BigNum(1));
    CHECK((a - a).isZero());
    CHECK(near(a + a, B("2e600")));
    CHECK((a + 1) == a); // 1 is far below a's precision
    CHECK(near(B("1e305") * 100, B("1e307")));
    CHECK(B("1e305").toDouble() == doctest::Approx(1e305));
    // Crossing back into the double range.
    const BigNum back = B("1e400") / B("1e398");
    CHECK(back.rawExponent() == 0.0);
    CHECK(back.toDouble() == doctest::Approx(100.0));
}

TEST_CASE("negative values and comparisons") {
    const BigNum n = -B("3e500");
    CHECK(n.isNegative());
    CHECK(n.mantissa() == doctest::Approx(-3.0));
    CHECK(n < BigNum(-1));
    CHECK(n < B("-2e500"));
    CHECK(B("-2e500") > n);
    CHECK(BigNum::compare(n, n) == 0);
    CHECK(near(n + B("5e500"), B("2e500")));
    CHECK((n * -1) == B("3e500"));
    CHECK(BigNum(-5) < BigNum(3));
    CHECK(BigNum(0) > BigNum(-1e-320));
    CHECK(B("2e-400") > B("1e-400"));
    CHECK(B("-1e-400") < BigNum(0));
}

TEST_CASE("parsing and text round trips") {
    CHECK(B("1e450").exponent() == 450.0);
    CHECK(B(" 1.5E400 ").mantissa() == doctest::Approx(1.5));
    CHECK(B("+12") == BigNum(12));
    CHECK(B("-0.25") == BigNum(-0.25));
    CHECK(B("1234.5") == BigNum(1234.5));
    CHECK(B(".5") == BigNum(0.5));
    CHECK(B("0") == BigNum(0));
    CHECK(B("0e999").isZero());
    CHECK(B("12345678901234567890123456789012345678901234567890").exponent() == 49.0);
    CHECK(B("2e-310").exponent() == -310.0);
    CHECK(B("inf").isInfinite());
    CHECK_FALSE(BigNum::parse("").has_value());
    CHECK_FALSE(BigNum::parse("abc").has_value());
    CHECK_FALSE(BigNum::parse("1e").has_value());
    CHECK_FALSE(BigNum::parse("1.5e400x").has_value());
    CHECK_FALSE(BigNum::parse("--1").has_value());
    for (const char* s : {"3.14159e512", "1.7976931348623157e308", "9.999999999999999e-301", "-4.2e-777", "123456789"}) {
        const BigNum v = B(s);
        CHECK(B(v.toString().c_str()) == v);
    }
    // %.17g mantissa + exponent (how a script may encode one) reads back exactly.
    const BigNum x = B("3.14159e512");
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.17ge%.0f", x.mantissa(), x.exponent());
    CHECK(B(buf) == x);
}

TEST_CASE("powers, including fractional ones at ~1e900") {
    CHECK(BigNum(2).pow(10) == BigNum(1024));
    CHECK(BigNum(-2).pow(3) == BigNum(-8));
    CHECK(BigNum(-2).pow(2) == BigNum(4));
    CHECK_FALSE(BigNum::powDefined(BigNum(-2), 0.5));
    CHECK(BigNum(0).pow(2).isZero());
    CHECK(BigNum(5).pow(0) == BigNum(1));
    const BigNum big = B("1e900");
    CHECK(big.pow(0.5).log10() == doctest::Approx(450.0));
    CHECK(big.pow(0.49).log10() == doctest::Approx(441.0));
    CHECK(B("4e900").pow(0.5).mantissa() == doctest::Approx(2.0));
    CHECK(BigNum(10).pow(1000).exponent() == 1000.0);
    CHECK(BigNum(1.07).pow(100000).log10() == doctest::Approx(100000.0 * std::log10(1.07)));
    CHECK(BigNum(10).pow(1e16).isInfinite());
    CHECK(B("1e-900").pow(2).exponent() == -1800.0);
    CHECK(BigNum::fromLog10(900.5).log10() == doctest::Approx(900.5));
    CHECK(BigNum::fromParts(15, 399) == B("1.5e400"));
    CHECK(BigNum::fromParts(1, 2.5).toDouble() == doctest::Approx(std::pow(10.0, 2.5)));
}

TEST_CASE("floor, ceil, division by zero") {
    CHECK(BigNum(2.7).floor() == BigNum(2));
    CHECK(BigNum(-2.2).floor() == BigNum(-3));
    CHECK(BigNum(2.2).ceil() == BigNum(3));
    CHECK(B("1.5e400").floor() == B("1.5e400"));
    CHECK(B("1e-400").floor().isZero());
    CHECK(B("-1e-400").floor() == BigNum(-1));
    CHECK((BigNum(1) / 0).isInfinite());
    CHECK((BigNum(-1) / 0).isNegative());
    CHECK((BigNum(1) / 0) > B("1e100000"));
    CHECK((BigNum(0) / 0).isZero());
}

TEST_CASE("geometric series: cost of n items and how many a budget buys") {
    BigNum sum = 0, c = 10;
    for (int i = 0; i < 25; ++i) {
        sum += c;
        c *= 1.07;
    }
    CHECK(near(BigNum::sumGeometric(10, 1.07, 25), sum, 1e-12));
    CHECK(BigNum::sumGeometric(10, 1.07, 1) == BigNum(10)); // exact: the first item costs base
    CHECK(BigNum::sumGeometric(10, 1.07, 2) == BigNum(10 + 10 * 1.07));
    CHECK(BigNum::sumGeometric(10, 1.07, 0).isZero());
    CHECK(BigNum::sumGeometric(10, 1, 7) == BigNum(70));
    CHECK(BigNum::maxAffordable(sum, 10, 1.07) == 25.0);
    CHECK(BigNum::maxAffordable(sum - 1, 10, 1.07) == 24.0);
    CHECK(BigNum::maxAffordable(9.99, 10, 1.07) == 0.0);
    CHECK(BigNum::maxAffordable(10, 10, 1.07) == 1.0);
    CHECK(BigNum::maxAffordable(100, 10, 1) == 10.0);

    // Costs past 1e308 and counts of ~1e5.
    const BigNum base = B("1e320");
    const double ratio = 1.0711;
    const BigNum cost = BigNum::sumGeometric(base, ratio, 100000);
    CHECK(cost.log10() == doctest::Approx(320.0 + 100000.0 * std::log10(ratio) - std::log10(ratio - 1.0)).epsilon(1e-9));
    const double n = BigNum::maxAffordable(cost, base, ratio);
    CHECK(n >= 99999.0);
    CHECK(n <= 100000.0);
    CHECK(BigNum::sumGeometric(base, ratio, n) <= cost);
    CHECK(BigNum::sumGeometric(base, ratio, n + 1) > cost);
    for (double count : {1.0, 2.0, 17.0, 63.0, 64.0, 65.0, 300.0, 5000.0, 123456.0}) {
        const BigNum budget = BigNum::sumGeometric(B("3e450"), 1.1472, count);
        const double got = BigNum::maxAffordable(budget, B("3e450"), 1.1472);
        CHECK(BigNum::sumGeometric(B("3e450"), 1.1472, got) <= budget);
        CHECK(BigNum::sumGeometric(B("3e450"), 1.1472, got + 1) > budget);
        CHECK(std::fabs(got - count) <= 1.0);
    }
    // ratio < 1: a converging series; a budget that covers it all buys infinitely many.
    CHECK(near(BigNum::sumGeometric(1, 0.5, 2000), BigNum(2)));
    CHECK(BigNum::maxAffordable(1.75, 1, 0.5) == 3.0);
    CHECK(std::isinf(BigNum::maxAffordable(2, 1, 0.5)));
}

TEST_CASE("fmt.number text: short, scientific, engineering") {
    auto f = [](const BigNum& v, NumberNotation n = NumberNotation::Short, int d = 2) { return formatNumber(v, n, d); };
    CHECK(f(0) == "0");
    CHECK(f(5) == "5");
    CHECK(f(1.5) == "1.5");
    CHECK(f(3.14159) == "3.14");
    CHECK(f(12.26) == "12.3");
    CHECK(f(999) == "999");
    CHECK(f(1234) == "1,234");
    CHECK(f(999999) == "999,999");
    CHECK(f(-1234) == "-1,234");
    CHECK(f(0.001) == "0");
    CHECK(f(1.5e6) == "1.50M");
    CHECK(f(2.5e9) == "2.50B");
    CHECK(f(1e33) == "1.00Dc");
    CHECK(f(B("2.5e37")) == "25.00aa");
    CHECK(f(B("1e39")) == "1.00ab");
    CHECK(f(B("1e2064")) == "1.00e2064"); // past "zz"
    CHECK(f(B("-1.5e400")) == "-15.00er"); // 1e399 is suffix 133: "er"
    CHECK(f(B("1.5e400"), NumberNotation::Scientific) == "1.50e400");
    CHECK(f(B("9.999e400"), NumberNotation::Scientific) == "1.00e401");
    CHECK(f(B("1.2e400"), NumberNotation::Engineering) == "12.00e399");
    CHECK(f(B("999.999e6"), NumberNotation::Engineering) == "1.00e9");
    CHECK(f(1.5e6, NumberNotation::Short, 0) == "2M");
    CHECK(f(1.5e6, NumberNotation::Short, 3) == "1.500M");
    CHECK(f(BigNum(1) / 0) == "inf");
    CHECK(parseNotation("sci") == NumberNotation::Scientific);
    CHECK(parseNotation("eng") == NumberNotation::Engineering);
    CHECK_FALSE(parseNotation("roman").has_value());
}

TEST_CASE("fmt.duration text") {
    CHECK(formatDuration(0) == "0s");
    CHECK(formatDuration(45.7) == "45s");
    CHECK(formatDuration(200) == "3m 20s");
    CHECK(formatDuration(180) == "3m");
    CHECK(formatDuration(3 * 3600 + 12 * 60) == "3h 12m");
    CHECK(formatDuration(14 * 3600) == "14h");
    CHECK(formatDuration(2 * 86400 + 4 * 3600 + 59) == "2d 4h");
    CHECK(formatDuration(-5) == "0s");
    CHECK(formatDuration(std::numeric_limits<double>::infinity()).find('d') != std::string::npos);
}

TEST_CASE("infinity is sticky; inf - inf, inf * 0 and inf / inf give 0") {
    const BigNum inf = BigNum::infinity(), ninf = BigNum::infinity(-1);
    CHECK((inf * 0.5).isInfinite());
    CHECK((inf / 2).isInfinite());
    CHECK((inf / -2) == ninf);
    CHECK((inf * B("-1e-900")) == ninf);
    CHECK((inf + B("-1e900")) == inf);
    CHECK((B("1e900") - inf) == ninf);
    CHECK((inf + inf) == inf);
    CHECK(inf.pow(0.5) == inf);
    CHECK(inf.pow(1e-9) == inf);
    CHECK(ninf.pow(3) == ninf);
    CHECK(ninf.pow(2) == inf);
    CHECK(inf.pow(-1).isZero());
    CHECK(inf.pow(0) == BigNum(1));
    CHECK((B("1e900") / inf).isZero());
    CHECK((inf - inf).isZero());
    CHECK((inf / inf).isZero());
    CHECK((inf * 0).isZero());
    CHECK((BigNum(0) * ninf).isZero());
    CHECK(inf.floor() == inf);
    CHECK(inf.log10() == std::numeric_limits<double>::infinity());
    CHECK(std::isinf(inf.toDouble()));
    CHECK(BigNum(2).pow(std::numeric_limits<double>::infinity()) == inf);
    CHECK(BigNum(0.5).pow(std::numeric_limits<double>::infinity()).isZero());
    CHECK(BigNum(1).pow(std::numeric_limits<double>::infinity()) == BigNum(1));
    // Knock-on: geometric series with an infinite budget or ratio.
    CHECK(std::isinf(BigNum::maxAffordable(inf, 1, 1.07)));
    CHECK(BigNum::maxAffordable(B("1e9000"), inf, 1.07) == 0.0);
    CHECK(BigNum::sumGeometric(1, std::numeric_limits<double>::infinity(), 100) == inf);
    CHECK(BigNum::sumGeometric(1, std::numeric_limits<double>::infinity(), 1) == BigNum(1));
    CHECK(BigNum::sumGeometric(inf, 1.07, 3) == inf);
    CHECK(BigNum::maxAffordable(B("1e500"), 1, std::numeric_limits<double>::infinity()) == 1.0);
}

TEST_CASE("a converging series with a budget past 1e300 is bought out") {
    CHECK(std::isinf(BigNum::maxAffordable(B("1e400"), 1, 0.5)));
    CHECK(std::isinf(BigNum::maxAffordable(1e300, 1, 0.5)));
    CHECK(std::isinf(BigNum::maxAffordable(B("1e9000"), B("1e8000"), 0.999)));
    CHECK(BigNum::maxAffordable(B("1e8002"), B("1e8000"), 0.999) == 105.0); // 0.999^n = 0.9
}

TEST_CASE("doubles outside the plain range convert exactly") {
    CHECK(BigNum(1.37e300) == B("1.37e300"));
    CHECK(BigNum(-2.5e305) == B("-2.5e305"));
    CHECK(BigNum(1.7976931348623157e308) == B("1.7976931348623157e308"));
    CHECK(BigNum(3e-310) == B("3e-310"));
    for (double v : {1.37e300, 1.7976931348623157e308, -9.87654321e302, 1e-300 * 0.37, 4.9406564584124654e-324,
                     2.2250738585072014e-308, -1.234567890123e-305}) {
        CAPTURE(v);
        CHECK(BigNum(v).toDouble() == v);
    }
    CHECK(BigNum(std::nan("")).isZero()); // C++: NaN becomes 0 (Luau raises an error)
}

TEST_CASE("999.96 rounds to 1,000 with its separator") {
    CHECK(formatNumber(999.96) == "1,000");
    CHECK(formatNumber(999.94) == "999.9");
    CHECK(formatNumber(-999.96) == "-1,000");
}

} // TEST_SUITE
