#include "Reader.h"
#include "Exception.h"

#include <stdexcept>
#include <string_view>
#include <algorithm>
#include <climits>
#include <variant>
namespace Lexer {
    bool validSymbol(const std::string& s)
    {
        // TODO Reader: Which ordinary and peculiar identifiers are valid?
        if(s.empty()) return false;
        if(s == "+" || s == "-" || s == "...") return true;
        if(!CharSets::is_initial(s[0])) return false;
        for(int i = 1; i < s.size(); ++i){
            if(!(CharSets::is_initial(s[i]) || CharSets::is_digit(s[i]) || CharSets::is_special_subsequent(s[i]))) return false;
        }
        return true;
    }

    bool CharSets::is_digit(char c)
    {
        // TODO Reader: Which characters are ASCII decimal digits?
        return c >= '0' && c <= '9';
    }

    bool CharSets::is_hex_digit(char c)
    {
        // TODO Reader: Which characters are hexadecimal digits?
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
    }

    bool CharSets::is_initial(char c)
    {
        // TODO Reader: Which characters may begin an identifier?
        if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
        std::string_view legal{"!$%&*/:<=>?^_~"};
        if(legal.find(c) != std::string_view::npos) return true;
        return false;
    }

    bool CharSets::is_special_subsequent(char c)
    {
        // TODO Reader: Which punctuation may follow an identifier's first character?
        std::string_view legal{"+.\-@"};
        return legal.find(c) != std::string_view::npos;
    }
    bool CharSets::is_peculiar_identifier(char c)
    {
        // TODO Reader: Which single special characters are identifiers?
        return c == '+' || c == '-';
    }

    bool CharSets::is_delimiter(char c)
    {
        // TODO Reader: Which whitespace and punctuation characters delimit tokens?
        return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n') || (static_cast<int>(c) == EOF) || (c == '(') || (c == ')') || (c == '"') || (c == ';') || (c == '\'') || (c == '\v') || (c == '\f');
    }

    bool digit_check(size_t radix, char c)
    {
        // TODO Reader: How should a digit be checked against the selected radix?
        if(radix == 2) return (c == '0') || (c == '1');
        if(radix == 8) return c >= '0' && c <= '7';
        if(radix == 10) return c >= '0' && c <= '9';
        if(radix == 16) return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
        return false;
    }

    int hex_val(char ch){
        if(ch >= '0' && ch <= '9') return ch - '0';
        if(ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
        if(ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
        return -1;
    }

    std::optional<unsigned long long> parse_unsigned_base(std::string_view sv, size_t base){
        if(sv.empty()) return std::nullopt;
        unsigned long long val{0};
        for(char ch : sv){
            if(!digit_check(base, ch)) return std::nullopt;
            const unsigned long long ud{static_cast<unsigned long long>(hex_val(ch))};
            if(val > (UINT64_MAX - ud) / base) return std::nullopt;
            val = val * base + ud;
        }
        return val;
    }

    std::optional<int> to_signed_int(unsigned long long mag, bool negative){
        if(!negative){
            if(mag > static_cast<unsigned long long>(INT_MAX)) return std::nullopt;
            return static_cast<int>(mag);
        }

        constexpr unsigned long long k{static_cast<unsigned long long>(INT_MAX) + 1ULL};
        if(mag > k) return std::nullopt;
        if(mag == k) return INT_MIN;
        return -static_cast<int>(mag);
    }

    unsigned long long gcd(unsigned long long m, unsigned long long n){
        return n == 0 ? m : gcd(n, m % n);
    }
    std::optional<std::variant<int, std::pair<int, int>>>
    validNumber(const std::string& s)
    {
        // TODO Reader: How should integers and exact rational numbers be distinguished?
        if(s.empty()) return std::nullopt;
        long long base{10}, pos{0};
        if(s[0] == '#'){
            if(s.size() < 2) return std::nullopt;
            if(!(s[1] == 'b' || s[1] == 'o' || s[1] == 'd' || s[1] == 'x')) return std::nullopt;
            pos = 2;
            if(s[1] == 'b') base = 2;
            if(s[1] == 'o') base = 8;
            if(s[1] == 'd') base = 10;
            if(s[1] == 'x') base = 16; 
        } 
        if(pos >= s.size()) return std::nullopt;
        bool negative{false};
        if(s[pos] == '+' || s[pos] == '-'){
            if(s[pos] == '-') negative = true;
            ++pos;
        }
        auto slash{s.find('/', pos)};
        if(slash == std::string::npos){
            std::string pure_s{s.substr(pos)};
            std::optional<unsigned long long> ans{parse_unsigned_base(pure_s, base)};
            if(ans == std::nullopt) return std::nullopt;
            std::optional<int> int_ans{to_signed_int(*ans, negative)};
            return int_ans;
        }
        else{
            if(s.find('/', slash + 1) != std::string::npos) return std::nullopt;
            std::string num_str{s.substr(pos, slash - pos)}, den_str{s.substr(slash + 1)};
            for(int i = 0; i < num_str.size(); ++i){
                if(!digit_check(base, num_str[i])) return std::nullopt;
            }
            for(int i = 0; i < den_str.size(); ++i){
                if(!digit_check(base, den_str[i])) return std::nullopt;
            }
            std::optional<unsigned long long> ull_num{parse_unsigned_base(num_str, base)};
            std::optional<unsigned long long> ull_den(parse_unsigned_base(den_str, base));
            if(ull_num == std::nullopt) return std::nullopt;
            if(ull_den == std::nullopt) return std::nullopt;
            if(*ull_den == 0) return std::nullopt;
            unsigned long long real_ull_num{*ull_num};
            unsigned long long real_ull_den{*ull_den};
            unsigned long long gcd_num_den{gcd(real_ull_num, real_ull_den)};
            real_ull_num /= gcd_num_den;
            real_ull_den /= gcd_num_den;
            std::optional<int> int_num{to_signed_int(real_ull_num, negative)};
            std::optional<int> int_den{to_signed_int(real_ull_den, false)};
            if(int_num == std::nullopt) return std::nullopt;
            if(int_den == std::nullopt) return std::nullopt;
            int real_int_num{*int_num};
            int real_int_den{*int_den};
            return std::make_pair(real_int_num, real_int_den);
        }

    }
}

namespace Reader {
    CharStream::CharStream(std::istream& input) : in_(input) {}

    int CharStream::peek() const
    {
        return in_.peek();
    }

    int CharStream::get()
    {
        const int character = in_.get();
        if (character == '\n') ++line_;
        return character;
    }

    void skip_ws_and_comments(CharStream& cs){
        while(true){
            int ch{cs.peek()};
            if(ch == EOF) return;
            if(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f'){
                cs.get();
                continue;
            }
            if(ch == ';'){
                while(true){
                    int c = cs.get();
                    if(c == '\n' || c == EOF) break;
                }
                continue;
            }
            return;
        }
    }

    bool at_delim(const CharStream& cs){
        int ch = cs.peek();
        if(ch == EOF || Lexer::CharSets::is_delimiter(ch)) return true;
        return false;
    }//下一个是不是delimiter
    std::string read_token(CharStream& cs){
        std::string tok;
        while(!at_delim(cs)){
            tok.push_back(static_cast<char>(cs.get()));
        }
        return tok;
    }//把cs转成string

    Datum make_number_datum(const std::variant<int, std::pair<int, int>>& num){
        const auto* it = std::get_if<int>(&num);
        if(it != nullptr) return Datum(new IntegerDatum(*it));
        const auto* rat{std::get_if<std::pair<int, int>>(&num)};
        return Datum(new RationalNumberDatum(*rat));
    }//把 Lexer::validNumber产出的整数或有理数对转换成对应的 Datum 节点

    Datum read_string_datum(CharStream& cs){
        cs.get();
        std::string out;
        while(true){
            int ch = cs.get();
            if(ch == EOF){
                throw SchemeException::Reader_Error("Unterminated string");
            }
            if(ch == '"') return Datum(new StringDatum(std::move(out)));
            if(ch == '\\'){
                int esc = cs.get();
                if(esc == EOF){
                    throw SchemeException::Reader_Error("Unterminated string");
                }
                switch(esc){
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t');  break;
                    case '\\': out.push_back('\\'); break;
                    case '"': out.push_back('"'); break;
                    default:
                        throw SchemeException::Reader_Error("Invalid escape");
                }
            }
            else out.push_back(static_cast<char>(ch));
        }
    }//把字符串变成datum

    Datum read_hash_datum(CharStream& cs){
        cs.get();//#;
        int ch = cs.peek();
        if(ch == EOF){
            throw SchemeException::Reader_Error("Unexpected EOF after '#'");
        }
        if(ch == 't' || ch == 'f'){
            cs.get();
            if(!at_delim(cs)){
                throw SchemeException::Reader_Error("Invalid boolean delimiter");
            }
            if(ch == 't') return Datum(new BooleanDatum(true));
            return Datum(new BooleanDatum(false));
        }
        if(ch == '\\'){
            cs.get();
            int nextch = cs.get();
            if(nextch == EOF || !at_delim(cs)){
                throw SchemeException::Reader_Error("Invalid character literal");
            }
            return Datum(new CharacterDatum(static_cast<char>(nextch)));
        }
        if(ch == 'b' || ch == 'o' || ch == 'd' || ch == 'x'){
            std::string tok{""};
            tok += '#';
            tok += static_cast<char>(cs.get());
            tok += read_token(cs);
            auto num{Lexer::validNumber(tok)};
            if(num == std::nullopt){
                throw SchemeException::Reader_Error("Invalid radix number: " + tok);
            } 
            return make_number_datum(*num);
        }
        throw SchemeException::Reader_Error("Invalid '#' literal");
    }//解析以#开头的字面量

    Datum build_list_datum(std::vector<Datum> elems, std::optional<Datum> tail){
        Datum acc = (tail == std::nullopt) ? NilAccessor::nil_datum() : *tail;
        for(auto it = elems.rbegin(); it != elems.rend(); ++it){
            Datum elem{std::move(*it)};
            acc = Datum(new PairDatum({std::move(elem), std::move(acc)}));
        }
        return acc;
    }//把列表变成pair

    Datum read_list_datum(CharStream& cs){
        cs.get();
        std::vector<Datum> elems;
        std::optional<Datum> tail;

        while(true){
            skip_ws_and_comments(cs);
            int ch = cs.peek();
            if(ch == EOF){
                throw SchemeException::Reader_Error("Unterminated list");
            }
            if(ch == ')'){
                cs.get();
                return build_list_datum(std::move(elems), std::move(tail));
            }
            if(ch == '.'){
                cs.get();
                if (cs.peek() == '.') {
                    cs.get();
                    if (cs.peek() != '.') throw SchemeException::Reader_Error("Invalid token");
                    cs.get();
                    if (!at_delim(cs)) throw SchemeException::Reader_Error("Invalid token");
                    elems.push_back(Datum(new SymbolDatum("...")));
                    continue;
                }
                if(!at_delim(cs) || elems.empty() || tail != std::nullopt){
                    throw SchemeException::Reader_Error("Invalid dotted list");
                }
                tail = read_datum(cs);
                skip_ws_and_comments(cs);
                if(cs.peek() != ')'){
                    throw SchemeException::Reader_Error("Expected ')' after dotted tail");
                }
                cs.get();
                return build_list_datum(std::move(elems), std::move(tail));
            }
            elems.push_back(read_datum(cs));
        }
    }//把列表变成vector，交给bild_list_datum
    Datum read_datum(CharStream& cs)
    {
        // TODO Reader: How should atoms, lists, comments, and abbreviations be read?
        skip_ws_and_comments(cs);

        int ch = cs.peek();
        if(ch == EOF){
            throw SchemeException::Reader_Error("Unexpected EOF");
        }

        switch(ch){
            case '(' : return read_list_datum(cs);
            case ')' : throw SchemeException::Reader_Error("Unexpected ')'");
            case '.' :{
                std::string tok(read_token(cs));
                if(tok == "..."){
                    return Datum(new SymbolDatum(std::move(tok)));
                }
                throw SchemeException::Reader_Error("Unexpected '.'"); 
            }
            case '\'' :{
                cs.get();
                Datum inner{read_datum(cs)};
                Datum sym_quote{Datum(new SymbolDatum{"quote"})};
                Datum tail = Datum(new PairDatum({std::move(inner), NilAccessor::nil_datum()}));
                return Datum(new PairDatum({std::move(sym_quote), std::move(tail)}));
            }
            case '"' : return read_string_datum(cs);
            case '#' : return read_hash_datum(cs);
            default :{
                std::string tok{read_token(cs)};
                auto it = Lexer::validNumber(tok);
                if(it != std::nullopt){
                    return make_number_datum(*it);
                }
                if(Lexer::validSymbol(tok)){
                    return Datum(new SymbolDatum(std::move((tok))));
                }
                throw SchemeException::Reader_Error("Invalid token: " + tok);
            }

        }
    }
}
