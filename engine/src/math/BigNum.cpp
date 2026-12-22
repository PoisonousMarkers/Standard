#include "math/BigNum.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace sd {

namespace {

// Every finite double from the smallest normal one up (|v| in [kPlainMin, kPlainMax)) is
// stored as a plain double (exponent 0), so converting one is exact both ways.
constexpr double kPlainMax = std::numeric_limits<double>::infinity();
constexpr double kPlainMin = std::numeric_limits<double>::min(); // 2.2e-308
constexpr double kLn10 = 2.302585092994045684;

double pow10(double k) {
    static constexpr double kTable[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                                        1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    if (k >= 0.0 && k <= 22.0) return kTable[static_cast<int>(k)];
    return std::pow(10.0, k);
}

// v (finite, non-zero) = mant * 10^exp with |mant| in [1, 10).
void split(double v, double& mant, double& exp) {
    double k = std::floor(std::log10(std::fabs(v)));
    double m;
    if (k >= 0.0) m = v / pow10(k);
    else if (k >= -300.0) m = v * pow10(-k);
    else m = (v * 1e300) * pow10(-k - 300.0); // subnormals
    if (std::fabs(m) >= 10.0) {
        m /= 10.0;
        k += 1.0;
    } else if (std::fabs(m) < 1.0) {
        m *= 10.0;
        k -= 1.0;
    }
    mant = m;
    exp = k;
}

bool plainRange(double v) {
    const double a = std::fabs(v);
    return a >= kPlainMin && a < kPlainMax;
}

// split() through the shortest decimal text of v, so a subnormal double gets exactly the
// mantissa that parsing its text would: BigNum(3e-310) == parse("3e-310"). (toDouble()
// gives v back, except for some subnormals within a few percent of 2.2e-308, whose 17
// digits a mantissa in [1, 10) can't hold: those come back one unit off in the last place.)
void splitExact(double v, double& mant, double& exp) {
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::scientific);
    const char* e = std::find(buf, r.ptr, 'e');
    double m = 0.0;
    int x = 0;
    if (r.ec == std::errc() && e != r.ptr && std::from_chars(buf, e, m).ec == std::errc() &&
        std::from_chars(e + 1 + (e[1] == '+' ? 1 : 0), r.ptr, x).ec == std::errc() && std::fabs(m) >= 1.0 &&
        std::fabs(m) < 10.0) {
        mant = m;
        exp = x;
        return;
    }
    split(v, mant, exp);
}

std::string shortest(double v) {
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

std::string wholeNumber(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f", v);
    return buf;
}

} // namespace

// --- Construction ---------------------------------------------------------------------

BigNum::BigNum(double value) { *this = canonical(value, 0.0); }

BigNum BigNum::canonical(double m, double e) {
    BigNum r;
    if (m == 0.0 || std::isnan(m) || std::isnan(e)) return r;
    if (std::isinf(m)) return infinity(m > 0.0 ? 1 : -1);
    if (e == 0.0 && plainRange(m)) {
        r.m_m = m;
        return r;
    }
    double mant = 0.0, s = 0.0;
    if (e == 0.0) splitExact(m, mant, s); // a double outside the plain range
    else split(m, mant, s);
    const double exp = e + s;
    if (exp >= kInfiniteExponent) return infinity(mant > 0.0 ? 1 : -1);
    if (exp <= -kInfiniteExponent) return r;
    if (exp >= -308.0 && exp <= 308.0) {
        const double v = exp >= 0.0 ? mant * pow10(exp) : mant / pow10(-exp);
        if (plainRange(v)) {
            r.m_m = v;
            return r;
        }
    }
    r.m_m = mant;
    r.m_e = exp;
    return r;
}

BigNum BigNum::fromParts(double mantissa, double exponent) {
    if (std::isnan(mantissa) || std::isnan(exponent)) return {};
    if (std::isinf(exponent)) return exponent > 0.0 && mantissa != 0.0 ? infinity(mantissa > 0.0 ? 1 : -1) : BigNum();
    const double whole = std::floor(exponent);
    if (whole != exponent) mantissa *= std::pow(10.0, exponent - whole);
    return canonical(mantissa, whole);
}

BigNum BigNum::fromLog10(double l) {
    if (std::isnan(l)) return {};
    if (l >= kInfiniteExponent) return infinity();
    if (l <= -kInfiniteExponent) return {};
    if (l > -290.0 && l < 290.0) return BigNum(std::pow(10.0, l));
    const double e = std::floor(l);
    return canonical(std::pow(10.0, l - e), e);
}

BigNum BigNum::infinity(int sign) {
    BigNum r;
    r.m_m = sign < 0 ? -1.0 : 1.0;
    r.m_e = kInfiniteExponent;
    return r;
}

std::optional<BigNum> BigNum::parse(std::string_view t) {
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t' || t.front() == '\n' || t.front() == '\r')) t.remove_prefix(1);
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\n' || t.back() == '\r')) t.remove_suffix(1);
    if (t.empty()) return std::nullopt;
    bool negative = false;
    if (t.front() == '-' || t.front() == '+') {
        negative = t.front() == '-';
        t.remove_prefix(1);
    }
    if (t == "inf" || t == "infinity") return infinity(negative ? -1 : 1);
    if (t.empty() || t.front() == '-' || t.front() == '+') return std::nullopt;

    // The common case: a double in the plain range, parsed (and rounded) exactly.
    double v = 0.0;
    auto [end, ec] = std::from_chars(t.data(), t.data() + t.size(), v);
    if (ec == std::errc() && end == t.data() + t.size() && (v == 0.0 || plainRange(v)))
        return BigNum(negative ? -v : v);

    // digits[.digits][(e|E)[+-]digits], any size.
    size_t i = 0;
    std::string intDigits, fracDigits;
    auto digit = [&](size_t k) { return k < t.size() && t[k] >= '0' && t[k] <= '9'; };
    while (digit(i)) intDigits += t[i++];
    if (i < t.size() && t[i] == '.') {
        ++i;
        while (digit(i)) fracDigits += t[i++];
    }
    if (intDigits.empty() && fracDigits.empty()) return std::nullopt;
    double expPart = 0.0;
    if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
        ++i;
        bool expNegative = false;
        if (i < t.size() && (t[i] == '-' || t[i] == '+')) expNegative = t[i++] == '-';
        if (!digit(i)) return std::nullopt;
        while (digit(i)) {
            expPart = std::min(expPart * 10.0 + (t[i] - '0'), 1e17);
            ++i;
        }
        if (expNegative) expPart = -expPart;
    }
    if (i != t.size()) return std::nullopt;
    const std::string all = intDigits + fracDigits;
    const size_t first = all.find_first_not_of('0');
    if (first == std::string::npos) return BigNum();
    const double decExp = static_cast<double>(intDigits.size()) - 1.0 - static_cast<double>(first) + expPart;
    std::string sig = all.substr(first, 40);
    sig.insert(1, ".");
    double mant = 0.0;
    std::from_chars(sig.data(), sig.data() + sig.size(), mant);
    return canonical(negative ? -mant : mant, decExp);
}

// --- Reading --------------------------------------------------------------------------

double BigNum::mantissa() const {
    if (m_m == 0.0 || m_e != 0.0) return m_m;
    double mant = 0.0, exp = 0.0;
    split(m_m, mant, exp);
    return mant;
}

double BigNum::exponent() const {
    if (m_m == 0.0 || m_e != 0.0) return m_e;
    double mant = 0.0, exp = 0.0;
    split(m_m, mant, exp);
    return exp;
}

double BigNum::toDouble() const {
    if (m_e == 0.0) return m_m;
    if (m_e > 308.0) return m_m > 0.0 ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
    if (m_e < -330.0) return m_m > 0.0 ? 0.0 : -0.0;
    // Through decimal text: correctly rounded, so BigNum(v).toDouble() == v for every double.
    const std::string text = shortest(m_m) + "e" + wholeNumber(m_e);
    double v = 0.0;
    if (std::from_chars(text.data(), text.data() + text.size(), v).ec == std::errc()) return v;
    if (m_e > 0.0) return m_m > 0.0 ? std::numeric_limits<double>::infinity() : -std::numeric_limits<double>::infinity();
    return m_m > 0.0 ? 0.0 : -0.0;
}

double BigNum::log10() const {
    if (m_m == 0.0) return -std::numeric_limits<double>::infinity();
    if (isInfinite()) return std::numeric_limits<double>::infinity();
    return std::log10(std::fabs(m_m)) + m_e;
}

std::string BigNum::toString() const {
    if (isInfinite()) return m_m > 0.0 ? "inf" : "-inf";
    if (m_e == 0.0) return shortest(m_m);
    return shortest(m_m) + "e" + wholeNumber(m_e);
}

// --- Arithmetic -----------------------------------------------------------------------

BigNum BigNum::floor() const {
    if (m_e == 0.0) return BigNum(std::floor(m_m));
    if (m_e > 0.0) return *this;
    return m_m > 0.0 ? BigNum() : BigNum(-1.0);
}

BigNum BigNum::ceil() const {
    if (m_e == 0.0) return BigNum(std::ceil(m_m));
    if (m_e > 0.0) return *this;
    return m_m > 0.0 ? BigNum(1.0) : BigNum();
}

BigNum BigNum::abs() const {
    BigNum r = *this;
    r.m_m = std::fabs(r.m_m);
    return r;
}

BigNum BigNum::operator-() const {
    BigNum r = *this;
    if (r.m_m != 0.0) r.m_m = -r.m_m;
    return r;
}

BigNum operator+(const BigNum& a, const BigNum& b) {
    if (a.isInfinite() || b.isInfinite()) {
        if (a.isInfinite() && b.isInfinite() && a.sign() != b.sign()) return {}; // inf - inf: undefined
        return a.isInfinite() ? a : b;
    }
    if (a.isZero()) return b;
    if (b.isZero()) return a;
    if (a.m_e == 0.0 && b.m_e == 0.0) {
        const double r = a.m_m + b.m_m;
        if (std::isfinite(r)) return BigNum::canonical(r, 0.0); // else past 1.8e308: below
    }
    double am = a.mantissa(), ae = a.exponent(), bm = b.mantissa(), be = b.exponent();
    const BigNum* big = &a;
    if (ae < be) {
        std::swap(am, bm);
        std::swap(ae, be);
        big = &b;
    }
    const double d = be - ae;
    if (d < -17.0) return *big;
    return BigNum::canonical(am + bm * pow10(d), ae);
}

BigNum operator-(const BigNum& a, const BigNum& b) { return a + (-b); }

BigNum operator*(const BigNum& a, const BigNum& b) {
    if (a.isZero() || b.isZero()) return {}; // inf * 0 too: undefined
    if (a.isInfinite() || b.isInfinite()) return BigNum::infinity(a.sign() * b.sign());
    if (a.m_e == 0.0 && b.m_e == 0.0) {
        const double r = a.m_m * b.m_m;
        if (std::isfinite(r) && plainRange(r)) return BigNum::canonical(r, 0.0);
    }
    return BigNum::canonical(a.mantissa() * b.mantissa(), a.exponent() + b.exponent());
}

BigNum operator/(const BigNum& a, const BigNum& b) {
    if (b.isZero()) return a.isZero() ? BigNum() : BigNum::infinity(a.sign());
    if (a.isZero()) return {};
    if (a.isInfinite()) return b.isInfinite() ? BigNum() : BigNum::infinity(a.sign() * b.sign()); // inf / inf: undefined
    if (b.isInfinite()) return {};
    if (a.m_e == 0.0 && b.m_e == 0.0) {
        const double r = a.m_m / b.m_m;
        if (std::isfinite(r) && plainRange(r)) return BigNum::canonical(r, 0.0);
    }
    return BigNum::canonical(a.mantissa() / b.mantissa(), a.exponent() - b.exponent());
}

int BigNum::compare(const BigNum& a, const BigNum& b) {
    const int sa = a.sign(), sb = b.sign();
    if (sa != sb) return sa < sb ? -1 : 1;
    if (sa == 0) return 0;
    if (a.m_e == 0.0 && b.m_e == 0.0) return a.m_m < b.m_m ? -1 : (a.m_m > b.m_m ? 1 : 0);
    const double ea = a.exponent(), eb = b.exponent();
    int r = 0;
    if (ea != eb) r = ea < eb ? -1 : 1;
    else {
        const double ma = std::fabs(a.mantissa()), mb = std::fabs(b.mantissa());
        r = ma < mb ? -1 : (ma > mb ? 1 : 0);
    }
    return sa < 0 ? -r : r;
}

bool BigNum::powDefined(const BigNum& base, double p) {
    if (std::isnan(p)) return false;
    if (base.isNegative() && p != std::floor(p)) return false;
    return true;
}

BigNum BigNum::pow(double p) const {
    if (p == 0.0) return BigNum(1.0);
    if (isZero()) return p > 0.0 ? BigNum() : infinity();
    if (!powDefined(*this, p)) return {};
    const int s = (isNegative() && std::fmod(std::fabs(p), 2.0) == 1.0) ? -1 : 1;
    if (isInfinite()) return p > 0.0 ? infinity(s) : BigNum();
    if (std::isinf(p)) { // |x| > 1 grows without end, |x| < 1 vanishes; a negative x: undefined (0)
        if (isNegative()) return {};
        const int c = compare(*this, BigNum(1.0));
        if (c == 0) return BigNum(1.0);
        return (c > 0) == (p > 0.0) ? infinity() : BigNum();
    }
    if (m_e == 0.0) {
        const double r = std::pow(m_m, p);
        if (std::isfinite(r) && plainRange(r)) return BigNum(r);
    }
    const double l = p * log10();
    if (l >= kInfiniteExponent) return infinity(s);
    if (l <= -kInfiniteExponent) return {};
    const double e = std::floor(l);
    return canonical(s * std::pow(10.0, l - e), e);
}

// --- Geometric series -------------------------------------------------------------------

BigNum BigNum::sumGeometric(const BigNum& base, double ratio, double n) {
    if (!(n > 0.0) || base.isZero() || !(ratio > 0.0)) return {};
    if (base.isInfinite()) return base;
    if (std::isinf(n)) return ratio >= 1.0 ? infinity(base.sign()) : base / (1.0 - ratio);
    if (ratio == 1.0) return base * n;
    if (std::isinf(ratio)) { // (r^n - 1) / (r - 1) -> r^(n - 1)
        if (n == 1.0) return base;
        return n > 1.0 ? infinity(base.sign()) : BigNum();
    }
    // Small whole counts: (r^n - 1) / (r - 1) by Horner, exact for n = 1 and 2.
    if (n == std::floor(n) && n <= 64.0) {
        double f = 1.0;
        for (double k = 1.0; k < n; k += 1.0) f = f * ratio + 1.0;
        if (std::isfinite(f)) return base * f;
    }
    const double x = n * std::log(ratio); // ln(r^n)
    if (std::fabs(x) < 680.0) return base * (std::expm1(x) / (ratio - 1.0));
    if (x > 0.0) return base * fromLog10(n * std::log10(ratio)) / (ratio - 1.0); // r^n - 1 == r^n here
    return base / (1.0 - ratio); // r^n == 0 here
}

double BigNum::maxAffordable(const BigNum& budget, const BigNum& base, double ratio) {
    if (!(ratio > 0.0) || base.sign() <= 0 || budget < base) return 0.0;
    if (budget.isInfinite()) return base.isInfinite() ? 0.0 : std::numeric_limits<double>::infinity();
    if (base.isInfinite()) return 0.0;
    if (ratio == 1.0) return std::floor((budget / base).toDouble());
    if (std::isinf(ratio)) return 1.0; // the second item already costs infinitely much
    const BigNum q = budget * (ratio - 1.0) / base;
    // ratio < 1: q <= -1 means the budget covers the whole (converging) series.
    if (ratio < 1.0 && q <= BigNum(-1.0)) return std::numeric_limits<double>::infinity();
    const double lnr = std::log(ratio);
    double n;
    if (q.m_e <= 0.0) {
        n = std::floor(std::log1p(q.toDouble()) / lnr);
    } else {
        n = std::floor(q.log10() * kLn10 / lnr); // ln(1 + q) == ln(q) here (q > 1.8e308)
    }
    if (!std::isfinite(n)) return n;
    n = std::max(n, 0.0);
    if (n >= 9e15) return n; // past exact whole numbers: no point refining
    for (int i = 0; i < 64 && n > 0.0 && sumGeometric(base, ratio, n) > budget; ++i) n -= 1.0;
    for (int i = 0; i < 64 && sumGeometric(base, ratio, n + 1.0) <= budget; ++i) n += 1.0;
    return n;
}

// --- Text -------------------------------------------------------------------------------

std::optional<NumberNotation> parseNotation(std::string_view name) {
    if (name == "short") return NumberNotation::Short;
    if (name == "sci" || name == "scientific") return NumberNotation::Scientific;
    if (name == "eng" || name == "engineering") return NumberNotation::Engineering;
    return std::nullopt;
}

namespace {

std::string fixed(double v, int digits) {
    char buf[400];
    std::snprintf(buf, sizeof(buf), "%.*f", digits, v);
    return buf;
}

std::string trimZeros(std::string s) {
    if (s.find('.') == std::string::npos) return s;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

std::string withCommas(double n) {
    const std::string digits = wholeNumber(std::floor(n));
    std::string out;
    const size_t len = digits.size();
    for (size_t i = 0; i < len; ++i) {
        out += digits[i];
        const size_t left = len - 1 - i;
        if (left > 0 && left % 3 == 0) out += ',';
    }
    return out;
}

// "", K, M, ... Dc, then aa .. zz; "" past zz (the caller falls back to scientific).
std::string suffix(long long index) {
    static const char* kNames[] = {"", "K", "M", "B", "T", "Qa", "Qi", "Sx", "Sp", "Oc", "No", "Dc"};
    constexpr long long kNamed = 12;
    if (index < kNamed) return kNames[index];
    const long long k = index - kNamed;
    const long long a = k / 26, b = k % 26;
    if (a >= 26) return {};
    return std::string{static_cast<char>('a' + a), static_cast<char>('a' + b)};
}

} // namespace

std::string formatNumber(const BigNum& value, NumberNotation notation, int digits) {
    digits = std::clamp(digits, 0, 15);
    if (value.isZero()) return "0";
    const std::string sign = value.isNegative() ? "-" : "";
    if (value.isInfinite()) return sign + "inf";
    double m = std::fabs(value.mantissa());
    double e = value.exponent();
    if (e < 6.0) {
        const double n = std::fabs(value.toDouble());
        std::string out;
        if (n < 10.0) out = trimZeros(fixed(n, digits));
        else if (n < 1000.0) {
            out = fixed(n, 1);
            // 999.96 rounds up to 1000.0: written as the whole number it became.
            out = std::strtod(out.c_str(), nullptr) >= 1000.0 ? withCommas(1000.0) : trimZeros(out);
        } else out = withCommas(n + 1e-9);
        return out == "0" ? out : sign + out;
    }
    auto scientific = [&] {
        std::string s = fixed(m, digits);
        double ex = e;
        if (std::strtod(s.c_str(), nullptr) >= 10.0) {
            s = fixed(m / 10.0, digits);
            ex += 1.0;
        }
        return sign + s + "e" + wholeNumber(ex);
    };
    if (notation == NumberNotation::Scientific) return scientific();
    double e3 = std::floor(e / 3.0) * 3.0;
    const double mant = m * pow10(e - e3);
    std::string s = fixed(mant, digits);
    if (std::strtod(s.c_str(), nullptr) >= 1000.0) {
        e3 += 3.0;
        s = fixed(mant / 1000.0, digits);
    }
    if (notation == NumberNotation::Engineering) return sign + s + "e" + wholeNumber(e3);
    const double index = e3 / 3.0;
    if (index > 1e6) return scientific();
    const std::string suf = suffix(static_cast<long long>(index));
    if (suf.empty()) return scientific();
    return sign + s + suf;
}

std::string formatDuration(double seconds) {
    if (!(seconds > 0.0)) seconds = 0.0;
    seconds = std::min(std::floor(seconds), 9e15);
    const long long total = static_cast<long long>(seconds);
    const long long d = total / 86400, h = (total / 3600) % 24, m = (total / 60) % 60, s = total % 60;
    auto two = [](long long a, const char* ua, long long b, const char* ub) {
        char buf[64];
        if (b > 0) std::snprintf(buf, sizeof(buf), "%lld%s %lld%s", a, ua, b, ub);
        else std::snprintf(buf, sizeof(buf), "%lld%s", a, ua);
        return std::string(buf);
    };
    if (d > 0) return two(d, "d", h, "h");
    if (h > 0) return two(h, "h", m, "m");
    if (m > 0) return two(m, "m", s, "s");
    return two(s, "s", 0, "");
}

} // namespace sd
