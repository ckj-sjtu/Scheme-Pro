#include "Analyzer.h"
#include "Exception.h"

#include <utility>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace AST {
    ASTNode::ASTNode(ASTNodeBase* value) : root(value) {}
    ASTNode::ASTNode(std::shared_ptr<ASTNodeBase> value) : root(std::move(value)) {}
    ASTNodeBase* ASTNode::operator->() const { return root.get(); }
    ASTNodeBase& ASTNode::operator*() const { return *root; }
    ASTNodeBase* ASTNode::get() const { return root.get(); }
}

namespace Analyzer {
    class LiteralNode final : public AST::ASTNodeBase{
        Datum_Utility::Datum value_;
    public:
        explicit LiteralNode(Datum_Utility::Datum value):value_(std::move(value)){}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override{
            return Evaluator::EvalResult(value_);
        }
    };

    class VariableNode final : public AST::ASTNodeBase{
        int depth_, slot_;
    public:
        explicit VariableNode(std::pair<int, int> address) : depth_{address.first}, slot_{address.second}{}
        Evaluator::EvalResult eval(Frame::Env& env, bool) const override{
            return Evaluator::EvalResult(env.get(depth_, slot_));
        }
    };

    class QuoteNode final : public AST::ASTNodeBase{
        Datum_Utility::Datum quoted_;//传入qoute后面的Datum
    public: 
        explicit QuoteNode(Datum_Utility::Datum quote) : quoted_{quote}{}
        Evaluator::EvalResult eval(Frame::Env&, bool) const override{
            return Evaluator::EvalResult(quoted_);
        }
    };

    class CallNode final : public AST::ASTNodeBase{
        AST::ASTNode operator_;
        std::vector<AST::ASTNode> operands_;
    public:
        explicit CallNode(AST::ASTNode operator_node, std::vector<AST::ASTNode> operands) : operator_{std::move(operator_node)}, operands_{std::move(operands)}{}
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override{
            auto procedure{Evaluator::evaluate(*operator_.get(), env, false)};
            std::vector<Datum_Utility::Datum> arguments;
            for(const auto& operand : operands_){
                arguments.push_back(Evaluator::evaluate(*operand.get(), env, false));
            }
            if(tail_position){
                return Evaluator::EvalResult::tail_call(std::move(procedure), std::move(arguments), env.shared_from_this());
            }
            auto result{Evaluator::apply(procedure, arguments, env)};
            return Evaluator::EvalResult(std::move(result));
        }
    };

    class IfNode final : public AST::ASTNodeBase{
        AST::ASTNode test_;//条件
        AST::ASTNode consequent_;//条件为真时
        std::optional<AST::ASTNode> alternative_;//条件为假时
    public:
        explicit IfNode(AST::ASTNode test, AST::ASTNode consequent, std::optional<AST::ASTNode> alternative) : test_{test}, consequent_(consequent), alternative_(alternative){}
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override{
            auto test_value{Evaluator::evaluate(*test_.get(), env ,false)};
            const bool is_false{test_value.getType() == Datum_Utility::Datum_Type::D_Boolean && !std::static_pointer_cast<Datum_Utility::BooleanDatum>(test_value.base)->value};
            if(!is_false){
                if(tail_position) return consequent_->eval(env, true);
                auto result{Evaluator::evaluate(*consequent_.get(), env, tail_position)};
                return Evaluator::EvalResult(std::move(result));
            }
            if(alternative_){
                if(tail_position) return (*alternative_)->eval(env, true);
                auto result{Evaluator::evaluate(*(alternative_->get()), env, tail_position)};
                return Evaluator::EvalResult{std::move(result)};
            }
            return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
        }
    };

    class BeginNode final : public AST::ASTNodeBase{
        std::vector<AST::ASTNode> expressions_;//后续的多个表达式
    public:
        explicit BeginNode(std::vector<AST::ASTNode> expressions) : expressions_{expressions}{}
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override{
            if(expressions_.empty()){
                throw SchemeException::Analyzer_Error("begin requires at least one expression");
            }
            for(size_t i = 0; i + 1 < expressions_.size(); ++i){
                (void)Evaluator::evaluate(*expressions_[i].get(), env, false);
            }
            const AST::ASTNode& last{expressions_.back()};
            if(tail_position) return last->eval(env, true);
            auto result{Evaluator::evaluate(*(last.get()), env, false)};
            return Evaluator::EvalResult{std::move(result)};
        }
    };

    class DefineNode final : public AST::ASTNodeBase{
        AST::ASTNode initializer_;
    public:
        explicit DefineNode(AST::ASTNode initializer) : initializer_(initializer){}
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_posion) const override{
            auto value{Evaluator::evaluate(*initializer_.get(), env, false)};
            env.add(std::move(value));
            return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
        }
    };

    class SetNode final : public AST::ASTNodeBase{
        int depth_;
        int slot_;
        AST::ASTNode value_;
    public:
        explicit SetNode(std::pair<int, int> address, AST::ASTNode value) : depth_{address.first}, slot_{address.second}, value_{std::move(value)}{}
        Evaluator::EvalResult eval(Frame::Env& env, bool) const override{
            auto new_value{Evaluator::evaluate(*value_.get(), env, false)};
            env.set(depth_, slot_, std::move(new_value));
            return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
        }
    };

    class LambdaNode final : public AST::ASTNodeBase{
        std::vector<std::string> parameters_;
        std::optional<std::string> rest_parameter_;
        std::vector<AST::ASTNode> body_;
    public:
        explicit LambdaNode(std::vector<std::string> parameters, std::optional<std::string> rest_parameter, std::vector<AST::ASTNode> body) : parameters_{parameters}, rest_parameter_{rest_parameter}, body_{body}{}
        Evaluator::EvalResult eval(Frame::Env& env, bool) const override{
            auto closure{std::make_shared<Evaluator::ClosureProcedure>(parameters_, rest_parameter_, body_, env.shared_from_this())};
            std::shared_ptr<Datum_Utility::DatumBase> base{std::move(closure)};
            Datum_Utility::Datum value{std::move(base)};
            return Evaluator::EvalResult(std::move(value));
        }
    };
    //读取symbol
    static std::string symbol_name(const Datum_Utility::Datum& datum){
        if(datum.getType() != Datum_Utility::Datum_Type::D_Symbol) throw SchemeException::Analyzer_Error("expected a symbol");
        auto symbol{std::static_pointer_cast<Datum_Utility::SymbolDatum>(datum.base)};
        return symbol->value;
    }
    //读取vector
    static std::vector<Datum_Utility::Datum> unpack_list(const Datum_Utility::Datum& datum){
        std::vector<Datum_Utility::Datum> elements;
        Datum_Utility::Datum current{datum};
        while(current.getType() == Datum_Utility::Datum_Type::D_Pair){
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(current.base)};
            elements.push_back(pair->value.first);
            current = pair->value.second;
        }
        if(current.getType() != Datum_Utility::Datum_Type::D_NIL) throw SchemeException::Analyzer_Error("expected a proper list");
        return elements;
    }
    
    static AST::ASTNode analyze_impl(const Datum_Utility::Datum& datum, Frame::CompileEnv& env, bool top_level);

    //把lambda的形式参数Datum拆成fixed和rest(可选)
    static void parse_formals(const Datum_Utility::Datum& formals, std::vector<std::string>& fixed, std::optional<std::string>& rest){
        Datum_Utility::Datum current{formals};
        while(current.getType() == Datum_Utility::Datum_Type::D_Pair){
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(current.base)};
            fixed.push_back(symbol_name(pair->value.first));
            current = pair->value.second;
        }
        if(current.getType() == Datum_Utility::Datum_Type::D_NIL){
        }
        else if(current.getType() == Datum_Utility::Datum_Type::D_Symbol){
            rest = symbol_name(current);
        }
        else throw SchemeException::Analyzer_Error("invalid lambda parameters");

        std::unordered_set<std::string> names;
        for(const auto& name : fixed){
            if(!names.insert(name).second) throw SchemeException::Analyzer_Error("duplicate parameter");
        }
        if(rest != std::nullopt && !names.insert(*rest).second) throw SchemeException::Analyzer_Error("duplicate rest parameter");
    }

    //把lambda的参数和函数体转换成一个LambdaNode
    static AST::ASTNode make_lambda(const Datum_Utility::Datum& formals, const std::vector<Datum_Utility::Datum>& body, Frame::CompileEnv& outer){
        if(body.empty())  throw SchemeException::Analyzer_Error("lambda requires a body");
        std::vector<std::string> parameters;
        std::optional<std::string> rest_parameter;
        parse_formals(formals, parameters, rest_parameter);
        std::vector<std::string> local_names{parameters};
        if(rest_parameter) local_names.push_back(*rest_parameter);
        Frame::CompileEnv child{&outer, local_names};
        std::vector<AST::ASTNode> body_ast;
        for(const auto& expression : body){
            body_ast.push_back(analyze_impl(expression, child, false));
        }
        return AST::ASTNode(new LambdaNode(std::move(parameters), std::move(rest_parameter), std::move(body_ast)));
    }

    //把变量名登记进编译环境
    static void reserve_global_name(Frame::CompileEnv& env, const std::string& name){
        if(!env.is_global()) throw SchemeException::Analyzer_Error("define is only allowed at top level");
        for(const auto& existing : env.local_vars){
            if(existing == name) throw SchemeException::Analyzer_Error("duplicate definition: " + name);
        }
        env.add(name);
    }
    AST::ASTNode analyze(const Datum_Utility::Datum& datum, Frame::CompileEnv& env){
        // TODO Analyzer: design the AST and analyze the core language.
        return analyze_impl(datum, env, true);
    }

    //输入datum,创建ASTNode top_level独立的作为一条表达式出现，没有嵌套在其他表达式里面
    static AST::ASTNode analyze_impl(const Datum_Utility::Datum& datum, Frame::CompileEnv& env, bool top_level){
        const auto type{datum.getType()};
        if(type == Datum_Utility::Datum_Type::D_Boolean || type == Datum_Utility::Datum_Type::D_Integer || type == Datum_Utility::Datum_Type::D_Rational || type == Datum_Utility::Datum_Type::D_Character || type == Datum_Utility::Datum_Type::D_String) return AST::ASTNode(new LiteralNode(datum));
        
        if(type == Datum_Utility::Datum_Type::D_Symbol){
            const std::string name{symbol_name(datum)};
            const auto address{env.resolve(name)};
            if(address.first < 0) throw SchemeException::Analyzer_Error("unbound variable: " + name);
            return AST::ASTNode(new VariableNode(address));
        }

        if(type == Datum_Utility::Datum_Type::D_NIL) throw SchemeException::Analyzer_Error("empty list is not an expression");
        if(type != Datum_Utility::Datum_Type::D_Pair) throw SchemeException::Analyzer_Error("unsupported datum in expression");
        
        const auto elements{unpack_list(datum)};
        if(elements.empty()) throw SchemeException::Analyzer_Error("empty application");
        const bool head_is_symbol{elements[0].getType() == Datum_Utility::Datum_Type::D_Symbol};
        const std::string head{head_is_symbol ? symbol_name(elements[0]) : ""};
        if(head_is_symbol && head == "quote"){
            if(elements.size() != 2) throw SchemeException::Analyzer_Error("quote expects one datum");
            return AST::ASTNode(new QuoteNode(elements[1]));
        }
        if(head_is_symbol && head == "if"){
            if(elements.size() != 3 && elements.size() != 4) throw SchemeException::Analyzer_Error("malformed if");
            auto test{analyze_impl(elements[1], env, false)};
            auto consequent{analyze_impl(elements[2], env, false)};
            std::optional<AST::ASTNode> alternative;
            if(elements.size() == 4) alternative = analyze_impl(elements[3], env, false);
            return AST::ASTNode(new IfNode(std::move(test), std::move(consequent), std::move(alternative)));
        }
        if(head_is_symbol && head == "begin"){
            if(elements.size() < 2) throw SchemeException::Analyzer_Error("begin requires at least one expression");
            std::vector<AST::ASTNode> expressions;
            for(size_t i = 1; i < elements.size(); ++i){
                expressions.push_back(analyze_impl(elements[i], env, top_level));
            }
            return AST::ASTNode(new BeginNode(expressions));
        }
        if(head_is_symbol && head == "lambda"){
            if(elements.size() < 3) throw SchemeException::Analyzer_Error("lambda requires parameters and a body");
            std::vector<Datum_Utility::Datum> body(elements.begin() + 2, elements.end());
            return make_lambda(elements[1], body, env);
        }
        if(head_is_symbol && head == "define"){
            if(!top_level || !env.is_global()){
                throw SchemeException::Analyzer_Error("define is only allowed at top level");
            }
        
            if(elements.size() < 3) throw SchemeException::Analyzer_Error("malformed define");
            const Datum_Utility::Datum& target{elements[1]};
            if(target.getType() == Datum_Utility::Datum_Type::D_Symbol){
                if(elements.size() != 3) throw SchemeException::Analyzer_Error("variable define expects one initializer");
                const std::string name{symbol_name(target)};
                reserve_global_name(env, name);
                try{
                    auto initializer{analyze_impl(elements[2], env, false)};
                    return AST::ASTNode(new DefineNode(std::move(initializer)));
                }catch(...){
                    env.remove_last();
                    throw;
                }
            }
            if(target.getType() == Datum_Utility::Datum_Type::D_Pair){
                auto target_pair{std::static_pointer_cast<Datum_Utility::PairDatum>(target.base)};
                const std::string name{symbol_name(target_pair->value.first)};
                const Datum_Utility::Datum  formals{target_pair->value.second};
                reserve_global_name(env, name);
                try{
                    std::vector<Datum_Utility::Datum> body{elements.begin() + 2, elements.end()};
                    auto initializer{make_lambda(formals, body, env)};
                    return AST::ASTNode(new DefineNode(std::move(initializer)));
                }catch(...){
                    env.remove_last();
                    throw;
                }
            }
        }
        if(head_is_symbol && head == "set!"){
            if(elements.size() != 3) throw SchemeException::Analyzer_Error("set! expects a variable and a value");
            const std::string name{symbol_name(elements[1])};
            const auto address{env.resolve(name)};
            if(address.first < 0) throw SchemeException::Analyzer_Error("set! of unbound variable: " + name);
            auto value{analyze_impl(elements[2], env, false)};
            return AST::ASTNode(new SetNode(address, std::move(value)));
        }

        auto operator_ast{analyze_impl(elements[0], env, false)};
        std::vector<AST::ASTNode> operandes;
        for(size_t i = 1; i < elements.size(); ++i){
            operandes.push_back(analyze_impl(elements[i], env, false));
        }
        return AST::ASTNode(new CallNode(std::move(operator_ast), std::move(operandes)));
    }
}
