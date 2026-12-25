#include "gameplay/Condition.h"
#include "gameplay/GameState.h"
#include <algorithm>
#include <climits>

namespace sd {

struct Condition::Node {
    enum class Kind { Int, Flag, Has, Selected, Not, Neg, Or, And, Eq, Ne, Lt, Le, Gt, Ge, Add, Sub };
    Kind kind = Kind::Int;
    int value = 0;    // Int
    std::string name; // Flag, Has, Selected
    std::shared_ptr<const Node> a, b;
};

namespace {

using Node = Condition::Node;
using NodePtr = std::shared_ptr<const Node>;

bool identStart(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
bool identChar(char c) { return identStart(c) || (c >= '0' && c <= '9') || c == ':' || c == '.'; }
bool digit(char c) { return c >= '0' && c <= '9'; }

// Recursive descent over the grammar in Condition.h. The first error wins; after it
// every rule returns null straight away.
class Parser {
public:
    explicit Parser(const std::string& text) : m_text(text) {}

    NodePtr parse(std::string& error) {
        NodePtr root = parseOr();
        skipSpace();
        if (m_error.empty() && m_pos < m_text.size()) fail("unexpected " + describe());
        error = m_error;
        return m_error.empty() ? root : nullptr;
    }

private:
    void skipSpace() {
        while (m_pos < m_text.size() && (m_text[m_pos] == ' ' || m_text[m_pos] == '\t' || m_text[m_pos] == '\r' || m_text[m_pos] == '\n'))
            ++m_pos;
    }
    char peek(size_t ahead = 0) const { return m_pos + ahead < m_text.size() ? m_text[m_pos + ahead] : '\0'; }
    bool failed() const { return !m_error.empty(); }

    // What sits at the cursor, for messages: "'x'" or "end of input".
    std::string describe() const {
        if (m_pos >= m_text.size()) return "end of input";
        return std::string("'") + m_text[m_pos] + "'";
    }
    void failAt(size_t pos, const std::string& message) {
        if (m_error.empty()) m_error = "col " + std::to_string(pos + 1) + ": " + message;
    }
    void fail(const std::string& message) { failAt(m_pos, message); }

    // Consumes `op` if it is next. A lone '&', '|' or '=' is reported, not skipped.
    bool accept(const char* op) {
        skipSpace();
        size_t n = 0;
        while (op[n]) ++n;
        if (m_text.compare(m_pos, n, op) != 0) return false;
        m_pos += n;
        return true;
    }

    static NodePtr make(Node::Kind kind, NodePtr a, NodePtr b = nullptr) {
        auto n = std::make_shared<Node>();
        n->kind = kind;
        n->a = std::move(a);
        n->b = std::move(b);
        return n;
    }

    NodePtr parseOr() {
        NodePtr left = parseAnd();
        while (!failed()) {
            skipSpace();
            if (peek() != '|') break;
            if (peek(1) != '|') {
                fail("expected '||'");
                break;
            }
            m_pos += 2;
            left = make(Node::Kind::Or, left, parseAnd());
        }
        return left;
    }

    NodePtr parseAnd() {
        NodePtr left = parseNot();
        while (!failed()) {
            skipSpace();
            if (peek() != '&') break;
            if (peek(1) != '&') {
                fail("expected '&&'");
                break;
            }
            m_pos += 2;
            left = make(Node::Kind::And, left, parseNot());
        }
        return left;
    }

    NodePtr parseNot() {
        skipSpace();
        if (peek() == '!' && peek(1) != '=') {
            ++m_pos;
            if (++m_depth > kMaxDepth) {
                fail("expression is nested too deeply");
                return nullptr;
            }
            NodePtr inner = parseNot();
            --m_depth;
            return make(Node::Kind::Not, inner);
        }
        return parseCmp();
    }

    NodePtr parseCmp() {
        NodePtr left = parseSum();
        if (failed()) return left;
        skipSpace();
        Node::Kind kind;
        if (accept("==")) kind = Node::Kind::Eq;
        else if (accept("!=")) kind = Node::Kind::Ne;
        else if (accept("<=")) kind = Node::Kind::Le;
        else if (accept(">=")) kind = Node::Kind::Ge;
        else if (accept("<")) kind = Node::Kind::Lt;
        else if (accept(">")) kind = Node::Kind::Gt;
        else {
            if (peek() == '=') fail("expected '=='");
            return left;
        }
        NodePtr right = parseSum();
        if (failed()) return nullptr;
        // "a < b < c" would compare a 0/1 result with c, which is never what was meant.
        skipSpace();
        char c = peek();
        if (c == '<' || c == '>' || (c == '=' && peek(1) == '=') || (c == '!' && peek(1) == '=')) {
            fail("comparisons can't be chained; use '&&'");
            return nullptr;
        }
        return make(kind, left, right);
    }

    NodePtr parseSum() {
        NodePtr left = parseUnary();
        while (!failed()) {
            skipSpace();
            if (peek() == '+') {
                ++m_pos;
                left = make(Node::Kind::Add, left, parseUnary());
            } else if (peek() == '-') {
                ++m_pos;
                left = make(Node::Kind::Sub, left, parseUnary());
            } else {
                break;
            }
        }
        return left;
    }

    NodePtr parseUnary() {
        skipSpace();
        if (peek() == '-') {
            ++m_pos;
            if (++m_depth > kMaxDepth) {
                fail("expression is nested too deeply");
                return nullptr;
            }
            NodePtr inner = parseUnary();
            --m_depth;
            return make(Node::Kind::Neg, inner);
        }
        return parsePrimary();
    }

    std::string readIdent() {
        size_t start = m_pos;
        while (m_pos < m_text.size() && identChar(m_text[m_pos])) ++m_pos;
        return m_text.substr(start, m_pos - start);
    }

    NodePtr parsePrimary() {
        skipSpace();
        char c = peek();
        if (digit(c)) {
            size_t start = m_pos;
            long long v = 0;
            bool overflow = false;
            while (digit(peek())) {
                v = v * 10 + (m_text[m_pos] - '0');
                if (v > INT_MAX) overflow = true, v = INT_MAX;
                ++m_pos;
            }
            if (overflow) {
                failAt(start, "number is too large");
                return nullptr;
            }
            if (identStart(peek())) {
                fail("unexpected " + describe() + " after a number");
                return nullptr;
            }
            auto n = std::make_shared<Node>();
            n->kind = Node::Kind::Int;
            n->value = static_cast<int>(v);
            return n;
        }
        if (c == '(') {
            ++m_pos;
            if (++m_depth > kMaxDepth) {
                fail("expression is nested too deeply");
                return nullptr;
            }
            NodePtr inner = parseOr();
            --m_depth;
            if (failed()) return nullptr;
            skipSpace();
            if (peek() != ')') {
                fail("expected ')'");
                return nullptr;
            }
            ++m_pos;
            return inner;
        }
        if (identStart(c)) {
            size_t start = m_pos;
            std::string name = readIdent();
            auto n = std::make_shared<Node>();
            if (name == "true" || name == "false") {
                n->kind = Node::Kind::Int;
                n->value = name == "true" ? 1 : 0;
                return n;
            }
            size_t afterName = m_pos;
            skipSpace();
            if (peek() == '(') {
                if (name != "has" && name != "selected") {
                    failAt(start, "unknown function '" + name + "' (use has(item) or selected(item))");
                    return nullptr;
                }
                ++m_pos;
                skipSpace();
                if (identStart(peek())) n->name = readIdent();
                else if (name == "has" || peek() != ')') {
                    fail("expected an item name");
                    return nullptr;
                }
                skipSpace();
                if (peek() != ')') {
                    fail("expected ')'");
                    return nullptr;
                }
                ++m_pos;
                n->kind = name == "has" ? Node::Kind::Has : Node::Kind::Selected;
                return n;
            }
            m_pos = afterName;
            n->kind = Node::Kind::Flag;
            n->name = std::move(name);
            return n;
        }
        if (m_pos >= m_text.size()) fail("expected a value, found end of input");
        else fail("expected a value, found " + describe());
        return nullptr;
    }

    static constexpr int kMaxDepth = 32; // keeps "((((..." from overflowing the stack: 200 was too many for a Windows debug build
    const std::string& m_text;
    size_t m_pos = 0;
    int m_depth = 0;
    std::string m_error;
};

// Wrapping arithmetic: authored data must never be able to trigger signed overflow.
int wrapAdd(int a, int b) { return static_cast<int>(static_cast<unsigned>(a) + static_cast<unsigned>(b)); }
int wrapSub(int a, int b) { return static_cast<int>(static_cast<unsigned>(a) - static_cast<unsigned>(b)); }

int evalNode(const Node& n, const GameState& s) {
    using K = Node::Kind;
    switch (n.kind) {
    case K::Int: return n.value;
    case K::Flag: return s.get(n.name);
    case K::Has: return s.has(n.name) ? 1 : 0;
    case K::Selected: return s.selectedItem() == n.name ? 1 : 0;
    case K::Not: return evalNode(*n.a, s) == 0 ? 1 : 0;
    case K::Neg: return wrapSub(0, evalNode(*n.a, s));
    case K::Or: return (evalNode(*n.a, s) != 0 || evalNode(*n.b, s) != 0) ? 1 : 0;
    case K::And: return (evalNode(*n.a, s) != 0 && evalNode(*n.b, s) != 0) ? 1 : 0;
    case K::Eq: return evalNode(*n.a, s) == evalNode(*n.b, s) ? 1 : 0;
    case K::Ne: return evalNode(*n.a, s) != evalNode(*n.b, s) ? 1 : 0;
    case K::Lt: return evalNode(*n.a, s) < evalNode(*n.b, s) ? 1 : 0;
    case K::Le: return evalNode(*n.a, s) <= evalNode(*n.b, s) ? 1 : 0;
    case K::Gt: return evalNode(*n.a, s) > evalNode(*n.b, s) ? 1 : 0;
    case K::Ge: return evalNode(*n.a, s) >= evalNode(*n.b, s) ? 1 : 0;
    case K::Add: return wrapAdd(evalNode(*n.a, s), evalNode(*n.b, s));
    case K::Sub: return wrapSub(evalNode(*n.a, s), evalNode(*n.b, s));
    }
    return 0;
}

void collect(const Node* n, bool items, std::vector<std::string>& out) {
    if (!n) return;
    bool isItem = n->kind == Node::Kind::Has || n->kind == Node::Kind::Selected;
    bool isFlag = n->kind == Node::Kind::Flag;
    if (((items && isItem) || (!items && isFlag)) && !n->name.empty() &&
        std::find(out.begin(), out.end(), n->name) == out.end())
        out.push_back(n->name);
    collect(n->a.get(), items, out);
    collect(n->b.get(), items, out);
}

} // namespace

Condition::Condition(std::string source) { *this = std::move(source); }

Condition& Condition::operator=(std::string source) {
    m_source = std::move(source);
    m_error.clear();
    m_root.reset();
    if (!empty()) m_root = Parser(m_source).parse(m_error);
    return *this;
}

bool Condition::eval(const GameState& state) const {
    if (!m_error.empty()) return false;
    if (!m_root) return true; // empty
    return evalNode(*m_root, state) != 0;
}

std::vector<std::string> Condition::flagsUsed() const {
    std::vector<std::string> out;
    collect(m_root.get(), false, out);
    return out;
}

std::vector<std::string> Condition::itemsUsed() const {
    std::vector<std::string> out;
    collect(m_root.get(), true, out);
    return out;
}

} // namespace sd
