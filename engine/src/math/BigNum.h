#pragma once
// BigNum: numbers far beyond a double's range (1e308), for idle / incremental games
// whose economy runs to 1e900 and more. A value is mantissa * 10^exponent; the
// exponent is a whole number kept in a double, so magnitudes up to about 10^(10^15)
// work. Precision is a double's (about 16 significant digits), which is what such
// games need: amounts are shown rounded and compared, never counted to the last unit
// once they are huge.
//
//   BigNum glow = BigNum::parse("1.5e400").value();
//   glow = glow * 3 + 10;                                  // 4.5e400
//   BigNum cost = BigNum::sumGeometric(10, 1.07, 25);       // 25 items, each 7% dearer
//   double n = BigNum::maxAffordable(glow, 10, 1.07);       // how many of them glow buys
//   std::string s = formatNumber(glow, NumberNotation::Short); // "450.00fn" style text
//
// Every finite double from 2.2e-308 (the smallest normal one) up, and 0, is stored as a
// plain double, so ordinary arithmetic on them is exactly double arithmetic:
// big(1234) + 1 == big(1235). Only values outside that range (past 1.8e308, or tinier
// than any normal double) are kept as a normalised mantissa in [1, 10) and an exponent. Negative values work; division by zero gives a signed "infinite" value
// (exponent kInfiniteExponent) that compares above everything else. Infinity is sticky:
// inf + x, inf * x, inf / x and inf^p (p > 0) stay infinite, x / inf and inf^p (p < 0)
// are 0. The undefined cases inf - inf, inf * 0 and inf / inf give 0 (the Luau `big`
// type raises an error for them instead). Every normal double converts exactly both ways,
// and subnormal ones like their text (BigNum(3e-310) == parse("3e-310"); a few near
// 2.2e-308 come back from toDouble() one unit off in the last place); a NaN becomes 0
// (Luau raises an error).
//
// The Luau `big` type (scripting/ScriptEngine.h, README "Scripting") wraps this class.
#include <optional>
#include <string>
#include <string_view>

namespace sd {

class BigNum {
public:
    // Exponents at or past this are "infinite" (a division by zero, an overflow).
    static constexpr double kInfiniteExponent = 1e15;

    BigNum() = default;
    BigNum(double value); // NOLINT(google-explicit-constructor): numbers mix freely with BigNum
    // mantissa * 10^exponent, normalised (the mantissa need not be in [1, 10)).
    static BigNum fromParts(double mantissa, double exponent);
    // 10^log10Value (log10Value may be huge, e.g. 900.5).
    static BigNum fromLog10(double log10Value);
    // "1234", "-1.5", "1.5e400", "2E-310", " 7 " (surrounding spaces are fine).
    static std::optional<BigNum> parse(std::string_view text);
    static BigNum infinity(int sign = 1);

    bool isZero() const { return m_m == 0.0; }
    bool isNegative() const { return m_m < 0.0; }
    bool isInfinite() const { return m_e >= kInfiniteExponent; }
    int sign() const { return m_m > 0.0 ? 1 : (m_m < 0.0 ? -1 : 0); }

    // Normalised parts: mantissa in [1, 10) (negative for negative values, 0 for 0) and
    // a whole exponent: 1.5e400 -> 1.5 and 400; 1234 -> 1.234 and 3.
    double mantissa() const;
    double exponent() const;
    // The nearest double: +-inf past 1.8e308, 0 below the smallest double.
    double toDouble() const;
    // log10(|x|); -inf for 0.
    double log10() const;
    std::string toString() const; // "1234", "0.5", "1.5e400" (parse reads it back exactly)

    BigNum floor() const;
    BigNum ceil() const;
    BigNum abs() const;
    // x^p. Undefined (returns 0) for a negative x and a fractional p: check powDefined.
    BigNum pow(double p) const;
    static bool powDefined(const BigNum& base, double p);

    friend BigNum operator+(const BigNum& a, const BigNum& b);
    friend BigNum operator-(const BigNum& a, const BigNum& b);
    friend BigNum operator*(const BigNum& a, const BigNum& b);
    friend BigNum operator/(const BigNum& a, const BigNum& b);
    BigNum operator-() const;
    BigNum& operator+=(const BigNum& b) { return *this = *this + b; }
    BigNum& operator-=(const BigNum& b) { return *this = *this - b; }
    BigNum& operator*=(const BigNum& b) { return *this = *this * b; }
    BigNum& operator/=(const BigNum& b) { return *this = *this / b; }

    // -1, 0, 1.
    static int compare(const BigNum& a, const BigNum& b);
    friend bool operator==(const BigNum& a, const BigNum& b) { return a.m_m == b.m_m && a.m_e == b.m_e; }
    friend bool operator!=(const BigNum& a, const BigNum& b) { return !(a == b); }
    friend bool operator<(const BigNum& a, const BigNum& b) { return compare(a, b) < 0; }
    friend bool operator<=(const BigNum& a, const BigNum& b) { return compare(a, b) <= 0; }
    friend bool operator>(const BigNum& a, const BigNum& b) { return compare(a, b) > 0; }
    friend bool operator>=(const BigNum& a, const BigNum& b) { return compare(a, b) >= 0; }

    // Geometric series for idle-game prices, where the first item costs `base` and each
    // next one `ratio` times more (ratio > 0):
    //   sumGeometric(base, ratio, n)   the price of the next n items = base * (ratio^n - 1) / (ratio - 1)
    //                                  (exact for n = 1; 0 for n <= 0)
    //   maxAffordable(budget, base, ratio)  the largest n with sumGeometric(base, ratio, n) <= budget
    //                                  (+inf when ratio < 1 and the budget covers the whole series)
    // Both work far past 1e308 and for n up to ~1e15.
    static BigNum sumGeometric(const BigNum& base, double ratio, double n);
    static double maxAffordable(const BigNum& budget, const BigNum& base, double ratio);

    // The raw storage: m * 10^e, with e == 0 for values in the plain double range
    // (finite and normal).
    double rawMantissa() const { return m_m; }
    double rawExponent() const { return m_e; }

private:
    static BigNum canonical(double m, double e);
    double m_m = 0.0;
    double m_e = 0.0;
};

// --- Number text for games -------------------------------------------------------------

enum class NumberNotation {
    Short,       // 1.50M, 25.00aa: K M B T Qa Qi Sx Sp Oc No Dc, then aa ab .. zz, then scientific
    Scientific,  // 1.50e400
    Engineering, // 12.00e399 (exponent a multiple of 3)
};
// "short", "sci" / "scientific", "eng" / "engineering".
std::optional<NumberNotation> parseNotation(std::string_view name);

// Values below one million are written plainly with thousands separators ("1,234",
// "12.5", "3.14"); larger ones in `notation` with `digits` decimals (0..15).
std::string formatNumber(const BigNum& value, NumberNotation notation = NumberNotation::Short, int digits = 2);
// "45s", "3m 20s", "3h 12m", "14h", "2d 4h" (two units at most; negative counts as 0).
std::string formatDuration(double seconds);

} // namespace sd
