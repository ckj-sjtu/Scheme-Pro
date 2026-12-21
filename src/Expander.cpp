#include "Expander.h"
#include "Exception.h"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <optional>

namespace{
    //判断一个Datum是不是指定符号
    bool is_symbol(const Datum_Utility::Datum& datum, const std::string& name){
        if(datum.getType() != Datum_Utility::Datum_Type::D_Symbol) return false;
        auto symbol{std::static_pointer_cast<Datum_Utility::SymbolDatum>(datum.base)};
        return symbol->value == name;
    }
    //取出符号的name
    std::string symbol_name(const Datum_Utility::Datum& datum){
        if(datum.getType() != Datum_Utility::Datum_Type::D_Symbol) throw std::runtime_error("expected a symbol");
        auto symbol{std::static_pointer_cast<Datum_Utility::SymbolDatum>(datum.base)};
        return symbol->value;
    }
    //把string包装成Datum
    Datum_Utility::Datum make_symbol(const std::string& name){
        return Datum_Utility::Datum(new Datum_Utility::SymbolDatum(name));
    }
    //把pair转换成vector
    std::vector<Datum_Utility::Datum> unpacked_list(const Datum_Utility::Datum& datum){
        std::vector<Datum_Utility::Datum> elements;
        Datum_Utility::Datum current{datum};
        while(current.getType() == Datum_Utility::Datum_Type::D_Pair){
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(current.base)};
            elements.push_back(pair->value.first);
            current = pair->value.second;
        }
        if(current.getType() != Datum_Utility::Datum_Type::D_NIL) throw std::runtime_error("expected a proper list");
        return elements;
    }
    //把vector转换成list
    Datum_Utility::Datum make_list(const std::vector<Datum_Utility::Datum>& elements){
        Datum_Utility::Datum result{Datum_Utility::NilAccessor::nil_datum()};
        for(auto it = elements.rbegin(); it != elements.rend(); ++it){
            result = Datum_Utility::Datum(new Datum_Utility::PairDatum({*it, std::move(result)}));
        }
        return result;
    }

    //收集输入里的符号
    void collect_symbols(const Datum_Utility::Datum& datum, std::unordered_set<std::string>& names){
        if(datum.getType() == Datum_Utility::Datum_Type::D_Symbol) names.insert(symbol_name(datum));
        else if(datum.getType() == Datum_Utility::Datum_Type::D_Pair){
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(datum.base)};
            collect_symbols(pair->value.first, names);
            collect_symbols(pair->value.second, names);
        }
    }

    //判断是不是proper_list
    bool try_proper_unpack_list(const Datum_Utility::Datum& datum, std::vector<Datum_Utility::Datum>& elements){
        Datum_Utility::Datum current{datum};
        while(current.getType() == Datum_Utility::Datum_Type::D_Pair){
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(current.base)};
            elements.push_back(pair->value.first);
            current = pair->value.second;
        }
        return current.getType() == Datum_Utility::Datum_Type::D_NIL;
    }

    bool is_core_syntax_identifier(const std::string& name){
        static const std::unordered_set<std::string> core_names{
            "quote",
            "if",
            "begin",
            "lambda",
            "define",
            "set!",
            "let",
            "letrec",
            "cond",
            "and",
            "or",
            "define-syntax",
            "syntax-rules",
            "else",
            "=>",
            "..."
        };

    return core_names.find(name) != core_names.end();
}

}
namespace Expander {
    struct Expander::Impl {
        // TODO Expander: design persistent macro, definition-section and hygiene state.
        struct Rule{
            Datum_Utility::Datum pattern;
            Datum_Utility::Datum replacement;
        };

        struct Macro{
            std::unordered_set<std::string> literals;
            std::vector<Rule> rules;
        };

        std::unordered_map<std::string, Macro> macros;//按宏名查找宏
        std::unordered_map<std::string, std::string> introduced_aliases;
        bool definition_section_open{true};//顶层是否仍允许定义宏
        std::size_t next_generated_name{0};//临时变量计数器
        std::unordered_set<std::string> used_names;//已经使用的名称

        std::string fresh_name();
        Datum_Utility::Datum expand_cond(const std::vector<Datum_Utility::Datum>& elements);
        Datum_Utility::Datum expand_cond_clauses(const std::vector<Datum_Utility::Datum>& clauses, std::size_t index);


        Datum_Utility::Datum expand_expression(const Datum_Utility::Datum& datum);
        Datum_Utility::Datum expand_let(const std::vector<Datum_Utility::Datum>& elements);

        Datum_Utility::Datum expand_letrec(const std::vector<Datum_Utility::Datum>& elements);

        Datum_Utility::Datum expand_and(const std::vector<Datum_Utility::Datum>& elements);
        Datum_Utility::Datum expand_or(const std::vector<Datum_Utility::Datum>& elements);

        void define_syntax(const std::vector<Datum_Utility::Datum>& elements);

        using CapturePath = std::vector<std::size_t>;
        using Captures = std::unordered_map<std::string, std::map<CapturePath, Datum_Utility::Datum>>;

        void collect_template_identifiers(const Datum_Utility::Datum& datum, const Captures& captures, std::unordered_set<std::string>& introduced, std::unordered_set<std::string>& bound) const;
        bool match_sequence(const std::vector<Datum_Utility::Datum>& patterns, const std::vector<Datum_Utility::Datum>& inputs, std::size_t pattern_index, std::size_t input_index, const std::string& macro_name, const std::unordered_set<std::string>& literals, Captures& captures, const CapturePath& path) const;
        bool match_pattern(const Datum_Utility::Datum& pattern, const Datum_Utility::Datum& input, const std::string& macro_name, const std::unordered_set<std::string>& literals, Captures& captures, const CapturePath& path) const;
        std::size_t repetition_count(const Datum_Utility::Datum& template_part, const Captures& captures, const CapturePath& path) const;
        Datum_Utility::Datum expand_template(const Datum_Utility::Datum& replacement, const Captures& captures, const CapturePath& path, const std::unordered_map<std::string, std::string>& renames) const;
        Datum_Utility::Datum expand_macro(const std::string& name, const Datum_Utility::Datum& input, const Macro& macro);
    };

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    Expander::~Expander() = default;
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

    //把let展开成lamda
    Datum_Utility::Datum Expander::Impl::expand_let(const std::vector<Datum_Utility::Datum>& elements){
        if(elements.size() < 3) throw std::runtime_error("let requires bindings and a body");
        const auto bindings{unpacked_list(elements[1])};
        std::vector<Datum_Utility::Datum> names;
        std::vector<Datum_Utility::Datum> initializers;
        for(const auto& binding : bindings){
            const auto parts = unpacked_list(binding);
            if(parts.size() != 2) throw std::runtime_error("malformed let binding");
            (void)symbol_name(parts[0]);//检查名字是symbol
            names.push_back(parts[0]);
            initializers.push_back(parts[1]);
        }

        std::vector<Datum_Utility::Datum> lambda_parts;
        lambda_parts.push_back(make_symbol("lambda"));
        lambda_parts.push_back(make_list(names));
        for(std::size_t i = 2; i < elements.size(); ++i) lambda_parts.push_back(elements[i]);
        Datum_Utility::Datum lambda{make_list(lambda_parts)};

        std::vector<Datum_Utility::Datum> applications;
        applications.push_back(std::move(lambda));
        for(auto& initializer : initializers){
            applications.push_back(std::move(initializer));
        }
        return expand_expression(make_list(applications));
    }

    //检查是否有需要展开的语法
    Datum_Utility::Datum Expander::Impl::expand_expression(const Datum_Utility::Datum& datum){
        if(datum.getType() != Datum_Utility::Datum_Type::D_Pair) return datum;
        const auto elements{unpacked_list(datum)};
        if(elements.empty()) return datum;
        if(is_symbol(elements[0], "quote")) return datum;
        if(is_symbol(elements[0], "cond")) return expand_cond(elements);
        if(is_symbol(elements[0], "letrec")) return expand_letrec(elements);
        if(is_symbol(elements[0], "let")) return expand_let(elements);
        if(is_symbol(elements[0], "and")) return expand_and(elements);
        if(is_symbol(elements[0], "or")) return expand_or(elements);
        if(is_symbol(elements[0], "define-syntax")) throw std::runtime_error("define-syntax is only allowed at top level");

        if(elements[0].getType() == Datum_Utility::Datum_Type::D_Symbol){
            const std::string name{symbol_name(elements[0])};
            const auto macro{macros.find(name)};
            if(macro != macros.end()) return expand_macro(name, datum, macro->second);
        }

        std::vector<Datum_Utility::Datum> expanded;
        expanded.push_back(expand_expression(elements[0]));
        if(is_symbol(elements[0], "lambda") || is_symbol(elements[0], "define")){
            if(elements.size() >= 2) expanded.push_back(elements[1]);
            for(std::size_t i = 2; i < elements.size(); ++i){
                expanded.push_back(expand_expression(elements[i]));
            }
        }
        else if(is_symbol(elements[0], "set!")){
            if(elements.size() >= 2) expanded.push_back(elements[1]);
            for(std::size_t i = 2; i < elements.size(); ++i) expanded.push_back(expand_expression(elements[i]));
        }
        else{
            for(std::size_t i = 1; i < elements.size(); ++i) expanded.push_back(expand_expression(elements[i]));
        }
        return make_list(expanded);
    }

    //普通表达式返回Datum，宏定义没有表达式，返回std::nullopt
    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& datum)
    {
        // TODO Expander: use impl_ to expand one datum or record a macro definition.
        // Default pass-through lets core-only INTEGRATION tests run before Subtask 5.
        collect_symbols(datum, impl_->used_names);
        if(datum.getType() == Datum_Utility::Datum_Type::D_Pair){
            const auto elements{unpacked_list(datum)};
            if(!elements.empty() && is_symbol(elements[0], "define-syntax")){
                if(!impl_->definition_section_open) throw std::runtime_error("define-syntax after expression");
                impl_->define_syntax(elements);
                return std::nullopt;
            }
            if(elements.empty() || !is_symbol(elements[0], "define")) impl_->definition_section_open = false;
        }
        return impl_->expand_expression(datum);
    }

    void Expander::register_aliases(Frame::CompileEnv& compile_environment) const
    {
        // TODO Expander: register definition-site aliases from impl_ in the compile environment.
        for(const auto& [introduced, original] : impl_->introduced_aliases){
            compile_environment.add_alias(introduced, original);
        }
    }

    //实现letrc的展开
    Datum_Utility::Datum Expander::Impl::expand_letrec(const std::vector<Datum_Utility::Datum>& elements){
        if(elements.size() < 3) throw std::runtime_error("letrec requires bindings and a body");
        const auto bindings{unpacked_list(elements[1])};
        std::vector<Datum_Utility::Datum> placeholders;//占位绑定
        std::vector<Datum_Utility::Datum> assignments;//赋值
        for(const auto& binding : bindings){
            const auto parts{unpacked_list(binding)};
            if(parts.size() != 2)  throw std::runtime_error("malformed letrec binding");
            (void)symbol_name(parts[0]);
            placeholders.push_back(make_list({parts[0], Datum_Utility::Datum(new Datum_Utility::BooleanDatum(false))}));
            assignments.push_back(make_list({make_symbol("set!"), parts[0], parts[1]}));
        }
            std::vector<Datum_Utility::Datum> let_form;
            let_form.push_back(make_symbol("let"));
            let_form.push_back(make_list(placeholders));
            for(auto& assignment : assignments){
                let_form.push_back(std::move(assignment));
            }
            for(std::size_t i = 2; i < elements.size(); ++i){
                let_form.push_back(std::move(elements[i]));
            }
            return expand_expression(make_list(let_form));
        
    }

    //生成临时变量名
    std::string Expander::Impl::fresh_name(){
        while(true){
            const std::string name{"__expander_tmp_" + std::to_string(next_generated_name++)};
            if(used_names.insert(name).second) return name;
        }
    }

    //去掉开头的cond，把剩下的元素传给Datum_Utility::Datum Expander::Impl::expand_cond_clauses
    Datum_Utility::Datum Expander::Impl::expand_cond(const std::vector<Datum_Utility::Datum>& elements){
        std::vector<Datum_Utility::Datum> clauses(elements.begin() + 1, elements.end());
        return expand_cond_clauses(clauses, 0);
    }

    //展开cond,clauses所有要处理的分支,index指向当前要处理的分支
    Datum_Utility::Datum Expander::Impl::expand_cond_clauses(const std::vector<Datum_Utility::Datum>& clauses, size_t index){
        if(index >= clauses.size()){
            Datum_Utility::Datum false_value(new Datum_Utility::BooleanDatum(false));
            return make_list({make_symbol("if"), false_value, false_value});
        }

        const auto parts{unpacked_list(clauses[index])};
        if(parts.empty()) throw std::runtime_error("empty cond clause");
        const bool is_last{(index + 1) == clauses.size()};
        const Datum_Utility::Datum& test{parts[0]};
        if(is_symbol(test, "else")){
            if(!is_last || parts.size() < 2) throw std::runtime_error("malformed cond else clause");
            
            std::vector<Datum_Utility::Datum> begin_parts;
            begin_parts.push_back(make_symbol("begin"));
            for(std::size_t i = 1; i < parts.size(); ++i) begin_parts.push_back(parts[i]);

            return expand_expression(make_list(begin_parts));
        }
        const Datum_Utility::Datum rest{expand_cond_clauses(clauses, index + 1)};//递归处理之后的所有分支

        const std::string temporary_name{fresh_name()};
        const Datum_Utility::Datum temporary{make_symbol(temporary_name)};

        //只含测试表达式
        if(parts.size() == 1){
            const Datum_Utility::Datum binding{make_list({temporary, test})};
            const Datum_Utility::Datum branch{make_list({make_symbol("if"), temporary, temporary, rest})};
            const Datum_Utility::Datum let_form{make_list({make_symbol("let"), make_list({binding}), branch})};
            return expand_expression(let_form);
        }

        //=>分支
        if(is_symbol(parts[1], "=>")){
            if(parts.size() != 3) throw std::runtime_error("malformed cond => clause");
            const Datum_Utility::Datum binding{make_list({temporary, test})};
            const Datum_Utility::Datum application{make_list({parts[2], temporary})};
            const Datum_Utility::Datum branch{make_list({make_symbol("if"), temporary, application, rest})};
            const Datum_Utility::Datum let_form{make_list({make_symbol("let"), make_list({binding}), branch})};

            return expand_expression(let_form);
        }

        //普通分支
        if(parts.size() < 2) throw std::runtime_error("malformed cond clause");
        std::vector<Datum_Utility::Datum> begin_parts;
        begin_parts.push_back(make_symbol("begin"));
        for(std::size_t i = 1; i < parts.size(); ++i) begin_parts.push_back(parts[i]);
        return expand_expression(make_list({make_symbol("if"), test, make_list(begin_parts), rest}));
    }


    //展开and
    Datum_Utility::Datum Expander::Impl::expand_and(const std::vector<Datum_Utility::Datum>& elements){
        if(elements.size() == 1) return Datum_Utility::Datum(new Datum_Utility::BooleanDatum(true));
        if(elements.size() == 2) return expand_expression(elements[1]);

        std::vector<Datum_Utility::Datum> rest;
        rest.push_back(make_symbol("and"));
        for(std::size_t i = 2; i < elements.size(); ++i) rest.push_back(elements[i]);
        const Datum_Utility::Datum expanded_rest{expand_expression(make_list(rest))};
        const Datum_Utility::Datum false_value(new Datum_Utility::BooleanDatum(false));
        return expand_expression(make_list({make_symbol("if"), expand_expression(elements[1]), expanded_rest, false_value}));
    }

    //展开or
    Datum_Utility::Datum Expander::Impl::expand_or(const std::vector<Datum_Utility::Datum>& elements){
        if(elements.size() == 1) return Datum_Utility::Datum(new Datum_Utility::BooleanDatum(false));
        if(elements.size() == 2) return expand_expression(elements[1]);

        const Datum_Utility::Datum temporary{make_symbol(fresh_name())};
        const Datum_Utility::Datum binding{make_list({temporary, elements[1]})};
        std::vector<Datum_Utility::Datum> rest;
        rest.push_back(make_symbol("or"));
        for(std::size_t i = 2; i < elements.size(); ++i) rest.push_back(elements[i]);
        const Datum_Utility::Datum expanded_rest{expand_expression(make_list(rest))};
        const Datum_Utility::Datum branch{make_list({make_symbol("if"), temporary, temporary, expanded_rest})};
        return expand_expression(make_list({make_symbol("let"), make_list({binding}), branch}));
    }

    //把宏保存到macros表
    void Expander::Impl::define_syntax(const std::vector<Datum_Utility::Datum>& elements){
        if(elements.size() != 3) throw std::runtime_error("malformed define-syntax");
        const std::string name{symbol_name(elements[1])};
        const auto syntax_rules{unpacked_list(elements[2])};
        if(syntax_rules.size() < 3 || !is_symbol(syntax_rules[0], "syntax-rules")) throw std::runtime_error("expected syntax-rules");
        Macro macro;
        const auto literals{unpacked_list(syntax_rules[1])};
        for(const auto& literal : literals){
            const std::string literal_name{symbol_name(literal)};
            if(!macro.literals.insert(literal_name).second) throw std::runtime_error("duplicate syntax-rules literal");
        }
        for(std::size_t i = 2; i < syntax_rules.size(); ++i){
            const auto rule_parts{unpacked_list(syntax_rules[i])};
            if(rule_parts.size() != 2) throw std::runtime_error("malformed syntax-rules rule");
            macro.rules.push_back({rule_parts[0], rule_parts[1]});
        }
            if(!macros.emplace(name, std::move(macro)).second) throw std::runtime_error("duplicate macro definition: " + name);
        
    }

    //比较宏pattern和Datum是否相同
    bool syntax_equal(const Datum_Utility::Datum& left,const Datum_Utility::Datum& right){
        using Type = Datum_Utility::Datum_Type;

        if (left.getType() != right.getType()) {
            return false;
        }

        switch (left.getType()) {
            case Type::D_Boolean:
                return std::static_pointer_cast<Datum_Utility::BooleanDatum>(
                        left.base)->value ==
                    std::static_pointer_cast<Datum_Utility::BooleanDatum>(
                        right.base)->value;

            case Type::D_Integer:
                return std::static_pointer_cast<Datum_Utility::IntegerDatum>(
                        left.base)->value ==
                    std::static_pointer_cast<Datum_Utility::IntegerDatum>(
                        right.base)->value;

            case Type::D_Rational:
                return std::static_pointer_cast<Datum_Utility::RationalNumberDatum>(
                        left.base)->value ==
                    std::static_pointer_cast<Datum_Utility::RationalNumberDatum>(
                        right.base)->value;

            case Type::D_Character:
                return std::static_pointer_cast<Datum_Utility::CharacterDatum>(
                        left.base)->value ==
                    std::static_pointer_cast<Datum_Utility::CharacterDatum>(
                        right.base)->value;

            case Type::D_String:
                return std::static_pointer_cast<Datum_Utility::StringDatum>(
                        left.base)->value ==
                    std::static_pointer_cast<Datum_Utility::StringDatum>(
                        right.base)->value;

            case Type::D_Symbol:
                return symbol_name(left) == symbol_name(right);

            case Type::D_Pair: {
                auto left_pair =
                    std::static_pointer_cast<Datum_Utility::PairDatum>(left.base);
                auto right_pair =
                    std::static_pointer_cast<Datum_Utility::PairDatum>(right.base);

                return syntax_equal(left_pair->value.first,
                                    right_pair->value.first) &&
                    syntax_equal(left_pair->value.second,
                                    right_pair->value.second);
            }

            case Type::D_NIL:
                return true;

            default:
                return left.base.get() == right.base.get();
        }
    }


    void Expander::Impl::collect_template_identifiers(const Datum_Utility::Datum& datum, const Captures& captures, std::unordered_set<std::string>& introduced, std::unordered_set<std::string>& bound) const{
        if (datum.getType() == Datum_Utility::Datum_Type::D_Symbol) {
            const std::string name = symbol_name(datum);

            if (name != "..." && captures.find(name) == captures.end() && macros.find(name) == macros.end() && !is_core_syntax_identifier(name)) {
                introduced.insert(name);
            }

            return;
        }

        if (datum.getType() != Datum_Utility::Datum_Type::D_Pair) {
            return;
        }

        std::vector<Datum_Utility::Datum> elements;

        if (try_proper_unpack_list(datum, elements) && elements.size() >= 2 && (is_symbol(elements[0], "let") || is_symbol(elements[0], "letrec"))) {
            const auto bindings = unpacked_list(elements[1]);

            for (const auto& binding : bindings) {
                const auto parts = unpacked_list(binding);

                if (!parts.empty() &&
                    parts[0].getType() ==
                        Datum_Utility::Datum_Type::D_Symbol) {
                    const std::string name = symbol_name(parts[0]);

                    if (captures.find(name) == captures.end()) {
                        bound.insert(name);
                    }
                }
            }
        }

        auto pair =
            std::static_pointer_cast<Datum_Utility::PairDatum>(datum.base);

        collect_template_identifiers(
            pair->value.first, captures, introduced, bound);
        collect_template_identifiers(
            pair->value.second, captures, introduced, bound);
    }

    //比较两串列表元素
    bool Expander::Impl::match_sequence(const std::vector<Datum_Utility::Datum>& patterns, const std::vector<Datum_Utility::Datum>& inputs, std::size_t pattern_index, std::size_t input_index, const std::string& macro_name, const std::unordered_set<std::string>& literals, Captures& captures, const CapturePath& path) const{
        //元素后面没有...
        if(pattern_index == patterns.size()) return input_index == inputs.size();
        const bool repeated{pattern_index + 1 < patterns.size() && is_symbol(patterns[pattern_index + 1], "...")};
        if(!repeated){
            if(input_index == inputs.size()) return false;
            Captures candidate{captures};
            if(!match_pattern(patterns[pattern_index], inputs[input_index], macro_name, literals, candidate, path)) return false;
            if(!match_sequence(patterns, inputs, pattern_index + 1, input_index + 1, macro_name, literals, candidate, path)) return false;
            captures = std::move(candidate);
            return true;
        }

        //元素后面有...
        const std::size_t maximum{inputs.size() - input_index};
        for(std::size_t count = maximum + 1; count > 0; --count){
            const std::size_t repetitions{count - 1};
            Captures candidate{captures};
            //遍历当前重复pattern,把重复pattern登记到candidate
            auto register_variables = [&](auto&& self, const Datum_Utility::Datum& datum)->void{
                if(datum.getType() == Datum_Utility::Datum_Type::D_Symbol){
                    const std::string name{symbol_name(datum)};
                    if(name != "_" && name != "..." && name != macro_name && literals.find(name) == literals.end()){
                        candidate.try_emplace(name);
                        return;
                    }  
                }
                if(datum.getType() == Datum_Utility::Datum_Type::D_Pair){
                        auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(datum.base)};
                        self(self, pair->value.first);
                        self(self, pair->value.second);
                    }
            };
            register_variables(register_variables, patterns[pattern_index]);
            bool matched{true};
            for(std::size_t i = 0; i < repetitions; ++i){
                CapturePath repeated_path{path};
                repeated_path.push_back(i);
                if(!match_pattern(patterns[pattern_index], inputs[input_index + i], macro_name, literals, candidate, repeated_path)){
                    matched = false;
                    break;
                }
            }
            if(!matched) continue;
            if(match_sequence(patterns, inputs, pattern_index + 2, input_index + repetitions, macro_name, literals, candidate, path)){
                captures = std::move(candidate);
                return true;
            }
        }   
        return false;
    }

    //计算当前...应该重复几次
    std::size_t Expander::Impl::repetition_count(const Datum_Utility::Datum& template_part, const Captures& captures, const CapturePath& path) const{
    std::unordered_set<std::string> template_variables;

    auto collect_variables =[&](auto&& self, const Datum_Utility::Datum& datum) -> void {
            if (datum.getType() == Datum_Utility::Datum_Type::D_Symbol) {
                const std::string name = symbol_name(datum);
                if (captures.find(name) != captures.end()) {
                    template_variables.insert(name);
                }
                return;
            }

            if (datum.getType() == Datum_Utility::Datum_Type::D_Pair) {
                auto pair =
                    std::static_pointer_cast<Datum_Utility::PairDatum>(
                        datum.base);

                self(self, pair->value.first);
                self(self, pair->value.second);
            }
        };
    collect_variables(collect_variables, template_part);
    if (template_variables.empty()) throw std::runtime_error("template ellipsis has no pattern variable");

    std::optional<std::set<std::size_t>> expected_indices;

    for (const auto& name : template_variables) {
        const auto& captured_values = captures.at(name);
        std::set<std::size_t> indices;

        // 先收集这个变量在当前路径下一层的所有重复编号。
        for (const auto& [capture_path, value] : captured_values) {
            (void)value;

            if (capture_path.size() > path.size() && std::equal(path.begin(), path.end(), capture_path.begin())) {
                indices.insert(capture_path[path.size()]);
            }
        }

        const bool participates =
            captured_values.empty() || !indices.empty();

        if (!participates) {
            continue;
        }

        if (!expected_indices) {
            expected_indices = indices;
        }
        else if (*expected_indices != indices) {
            throw std::runtime_error("inconsistent repetitions in template");
        }
    }

    if (!expected_indices) {
        throw std::runtime_error("template ellipsis has no variable at this repetition level");
    }

    std::size_t expected_index = 0;

    for (const std::size_t index : expected_indices.value()) {
        if (index != expected_index) {
            throw std::runtime_error("non-contiguous repetition indices");
        }

        ++expected_index;
    }

    return expected_index;
}

    //比较pattern Datum和input Datum
    bool Expander::Impl::match_pattern(const Datum_Utility::Datum& pattern, const Datum_Utility::Datum& input, const std::string& macro_name, const std::unordered_set<std::string>& literals, Captures& captures, const CapturePath& path) const{
        if(pattern.getType() == Datum_Utility::Datum_Type::D_Symbol){
            const std::string name{symbol_name(pattern)};
            if(name == "_") return true;
            if(name == macro_name || literals.find(name) != literals.end()) return is_symbol(input, name);
            auto& values{captures[name]};
            auto [found, inserted] = values.emplace(path, input);
            return inserted || syntax_equal(found->second, input);
        }
        if(pattern.getType() == Datum_Utility::Datum_Type::D_Pair){
            std::vector<Datum_Utility::Datum> pattern_elements;
            std::vector<Datum_Utility::Datum> input_elements;

            const bool pattern_is_list{try_proper_unpack_list(pattern, pattern_elements)};
            if(pattern_is_list){
                if(!try_proper_unpack_list(input, input_elements)) return false; 
                return match_sequence(pattern_elements, input_elements, 0, 0, macro_name, literals, captures, path);
            }
            if(input.getType() != Datum_Utility::Datum_Type::D_Pair) return false;

            auto pattern_pair{std::static_pointer_cast<Datum_Utility::PairDatum>(pattern.base)};
            auto input_pair{std::static_pointer_cast<Datum_Utility::PairDatum>(input.base)};
            return match_pattern(pattern_pair->value.first, input_pair->value.first, macro_name, literals, captures, path) && match_pattern(pattern_pair->value.second, input_pair->value.second, macro_name, literals, captures, path);
        }
        return syntax_equal(pattern, input);
    }

    //pattern变量的替换
    Datum_Utility::Datum Expander::Impl::expand_template(const Datum_Utility::Datum& replacement, const Captures& captures, const CapturePath& path, const std::unordered_map<std::string, std::string>& renames) const{
        //展开symbol
        if(replacement.getType() == Datum_Utility::Datum_Type::D_Symbol){
            const std::string name{symbol_name(replacement)};
            const auto found{captures.find(name)};
            if(found != captures.end()){
                for(std::size_t length = path.size() + 1; length > 0; --length){
                    const CapturePath prefix(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(length - 1));
                    const auto value{found->second.find(prefix)};
                    if(value != found->second.end()) return value->second;
                }
            }
            const auto renamed = renames.find(name);
            if (renamed != renames.end()) return make_symbol(renamed->second);
            return replacement;
        }

        //展开pair
        if(replacement.getType() != Datum_Utility::Datum_Type::D_Pair) return replacement;
        std::vector<Datum_Utility::Datum> elements;
        if(try_proper_unpack_list(replacement, elements)){
            std::vector<Datum_Utility::Datum> expanded;
            for(std::size_t i = 0; i < elements.size();){
                const bool repeated{i + 1 < elements.size() && is_symbol(elements[i + 1], "...")};
                if(!repeated){
                    expanded.push_back(expand_template(elements[i], captures, path, renames));
                    ++i;
                    continue;
                }
                const std::size_t count{repetition_count(elements[i], captures, path)};
                for(std::size_t j = 0; j < count; ++j){
                    CapturePath repeated_path{path};
                    repeated_path.push_back(j);
                    expanded.push_back(expand_template(elements[i], captures, repeated_path, renames));
                }
                i += 2;
            }
            return make_list(expanded);
        }
        auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(replacement.base)};
        return Datum_Utility::Datum(new Datum_Utility::PairDatum({expand_template(pair->value.first, captures, path, renames), expand_template(pair->value.second, captures, path, renames)}));
        return replacement;
    }

    //完全替换，然后展开
    Datum_Utility::Datum Expander::Impl::expand_macro(const std::string& name, const Datum_Utility::Datum& input, const Macro& macro){
        for(const auto& rule  : macro.rules){
            Captures captures;
            CapturePath path;
            if(match_pattern(rule.pattern, input, name, macro.literals, captures, path)){
                std::unordered_set<std::string> introduced;
                std::unordered_set<std::string> bound;

                collect_template_identifiers(rule.replacement, captures, introduced, bound);

                std::unordered_map<std::string, std::string> renames;

                for (const auto& original_name : introduced) {
                    const std::string fresh = fresh_name();
                    renames.emplace(original_name, fresh);

                    if (bound.find(original_name) == bound.end()) {
                        introduced_aliases.insert_or_assign(fresh, original_name);
                    }
                }

                return expand_expression(
                    expand_template(rule.replacement, captures, path, renames));
            }
        }
        throw std::runtime_error("no syntax-rules pattern matched: " + name);
    }
}
