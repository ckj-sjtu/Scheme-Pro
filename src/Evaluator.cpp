#include "Evaluator.h"
#include "Analyzer.h"

#include <iostream>
#include <ostream>
#include <stdexcept>
#include <utility>
#include <limits>
#include <cstdint>
#include <numeric>

namespace {
    [[noreturn]] void evaluation_not_implemented()
    {
        throw std::logic_error("TODO Evaluation: evaluator is not implemented");
    }

    struct ExactNumber{
        long long numerator;
        long long denominator;
    };
    
    //取绝对值
    unsigned long long magnitude(long long value){
        if(value >= 0) return static_cast<unsigned long long>(value);
        return static_cast<unsigned long long>(-(value + 1)) + 1;
    }

    //最大公约数
    unsigned long long gcd(unsigned long long a, unsigned long long b){
        return b == 0 ? a : gcd(b ,a % b);
    }

    //约分
    ExactNumber normalize(ExactNumber number){
        if(number.denominator == 0) throw std::runtime_error("zero denominator");
        if(number.denominator < 0){
            number.numerator = -number.numerator;
            number.denominator = -number.denominator;
        }
        const unsigned long long gcd_{gcd(magnitude(number.numerator), static_cast<unsigned long long>(number.denominator))};
        const long long divisor = static_cast<long long>(gcd_);
        number.numerator /= divisor;
        number.denominator /= divisor;
        return number;
    }

    //把整数/有理数的Datum转成分子，分母
    ExactNumber exact_number(const Datum_Utility::Datum& value){
        if(value.getType() == Datum_Utility::Datum_Type::D_Integer){
            auto integer{std::static_pointer_cast<Datum_Utility::IntegerDatum>(value.base)};
            return {integer->value, 1};
        }

        if(value.getType() == Datum_Utility::Datum_Type::D_Rational){
            auto rational{std::static_pointer_cast<Datum_Utility::RationalNumberDatum>(value.base)};
            return normalize({rational->value.first, rational->value.second});
        }
        throw std::runtime_error("expected a number");
    }

    //把计算出的分数转换成Datum
    Datum_Utility::Datum make_number(ExactNumber number){
        number = normalize(number);
        if(number.numerator < std::numeric_limits<int>::min() || number.numerator > std::numeric_limits<int>::max() || number.denominator > std::numeric_limits<int>::max()) throw std::runtime_error("numeric result out of range");
        const int numerator{static_cast<int>(number.numerator)};
        const int denominator{static_cast<int>(number.denominator)};

        if(denominator == 1) return Datum_Utility::Datum(new Datum_Utility::IntegerDatum(numerator));
        return Datum_Utility::Datum(new Datum_Utility::RationalNumberDatum(std::make_pair(numerator, denominator)));
    }

    //有理数相加
    //1.检查会不会超出long long
    long long checked_add(long long left, long long right){
        if((right > 0 && left > std::numeric_limits<long long>::max() - right) || (right < 0 && left < std::numeric_limits<long long>::min() - right)){
            throw std::runtime_error("numeric intermediate overflow");
        }
        return left + right;
    }

    //2.四则运算
    ExactNumber add_numbers(ExactNumber left, ExactNumber right){
        return normalize({checked_add(left.numerator * right.denominator, right.numerator * left.denominator), left.denominator * right.denominator});
    }
    ExactNumber substract_numbers(ExactNumber left, ExactNumber right){
        return normalize({checked_add(left.numerator * right.denominator, -(left.denominator * right.numerator)), left.denominator * right.denominator});
    }
    ExactNumber multiply_numbers(ExactNumber left, ExactNumber right){
        return normalize({left.numerator * right.numerator, left.denominator * right.denominator});
    }
    ExactNumber divide_numbers(ExactNumber left, ExactNumber right){
        if(right.numerator == 0) throw std::runtime_error("division by zero");
        return normalize({left.numerator * right.denominator, left.denominator * right.numerator});
    }



    //把bool包装成BooleanDatum
    Datum_Utility::Datum make_boolean(bool value){
        return Datum_Utility::Datum(new Datum_Utility::BooleanDatum(value));
    }
    //比较种类
    enum class NumericComparison{
        equal,
        less,
        greater,
        less_equal,
        greater_equal
    };

    //比较函数
    bool compare_exact(ExactNumber left, ExactNumber right, NumericComparison comparison){
        const long long left_scaled{left.numerator * right.denominator};
        const long long right_scaled{right.numerator * left.denominator};

        switch(comparison){
            case NumericComparison::equal:
                return left_scaled == right_scaled;
            case NumericComparison::less:
                return left_scaled < right_scaled;
            case NumericComparison::greater:
                return left_scaled > right_scaled;
            case NumericComparison::less_equal:
                return left_scaled <= right_scaled;
            case NumericComparison::greater_equal:
                return left_scaled >= right_scaled;
        }

        return false;
    }
    
    //检查参数数量
    void require_at_least(const std::vector<Datum_Utility::Datum>& arguments, std::size_t minimum, const std::string& name){
        if(arguments.size() < minimum) throw std::runtime_error(name + " expects at least " + std::to_string(minimum) +" arguments");
    }

    //精确参数数量检查
    void require_exact(const std::vector<Datum_Utility::Datum>& arguments, size_t expected, const std::string& name){
        if(arguments.size() != expected) throw std::runtime_error(name + " expects " + std::to_string(expected) +" arguments");
    }

    //判断是否是整数或有理数
    bool is_number_type(Datum_Utility::Datum_Type type){
        return type == Datum_Utility::Datum_Type::D_Integer || type == Datum_Utility::Datum_Type::D_Rational;
    }
    //eq?对整数，布尔值，符号比较内容，其他比较是否指向同一个对象
    bool eq_value(const Datum_Utility::Datum& left, const Datum_Utility::Datum& right){
        if(left.getType() != right.getType()) return false;
        switch(left.getType()){
            case Datum_Utility::Datum_Type::D_Integer:
                return std::static_pointer_cast<Datum_Utility::IntegerDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::IntegerDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_Boolean:
                return std::static_pointer_cast<Datum_Utility::BooleanDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::BooleanDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_Symbol:
                return std::static_pointer_cast<Datum_Utility::SymbolDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::SymbolDatum>(right.base)->value;
            default:
                return left.base.get() == right.base.get();
        }
    }
    //equal?递归比较pair，按值比较字符串，字符，数值
    bool equal_value(const Datum_Utility::Datum& left, const Datum_Utility::Datum& right){
        const auto left_type{left.getType()};
        const auto right_type{right.getType()};
        const bool left_is_number{left_type == Datum_Utility::Datum_Type::D_Integer || left_type == Datum_Utility::Datum_Type::D_Rational};
        const bool right_is_number{right_type == Datum_Utility::Datum_Type::D_Integer || right_type == Datum_Utility::Datum_Type::D_Rational};
        if(left_is_number && right_is_number){
            return compare_exact(exact_number(left), exact_number(right), NumericComparison::equal);
        }
        if(left_type != right_type) return false;
        switch(left_type){
            case Datum_Utility::Datum_Type::D_Boolean:
                return std::static_pointer_cast<Datum_Utility::BooleanDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::BooleanDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_Character:
                return  std::static_pointer_cast<Datum_Utility::CharacterDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::CharacterDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_String:
                return std::static_pointer_cast<Datum_Utility::StringDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::StringDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_Symbol:
                return std::static_pointer_cast<Datum_Utility::SymbolDatum>(left.base)->value == std::static_pointer_cast<Datum_Utility::SymbolDatum>(right.base)->value;
            case Datum_Utility::Datum_Type::D_Pair:{
                auto left_pair{std::static_pointer_cast<Datum_Utility::PairDatum>(left.base)};
                auto right_pair{std::static_pointer_cast<Datum_Utility::PairDatum>(right.base)};
                return equal_value(left_pair->value.first, right_pair->value.first) && equal_value(left_pair->value.second, right_pair->value.second);
            }
            case Datum_Utility::Datum_Type::D_NIL:
                return true;
            default:
                return left.base.get() == right.base.get();
        }
    }
}
namespace Evaluator {
    EvalResult::EvalResult(Datum value) : result(std::move(value)) {}
    EvalResult::EvalResult(TailCall call) : result(std::move(call)) {}
    EvalResult EvalResult::tail_call(Datum procedure, std::vector<Datum> arguments,
                                     std::shared_ptr<Env> environment)
    {
        return TailCall{std::move(procedure), std::move(arguments), std::move(environment)};
    }

    ProcedureDatum::ProcedureDatum(Datum_Type type) : DatumBase(type) {}
    void ProcedureDatum::write(std::ostream& output) const { output << "#<procedure>"; }

    PrimitiveProcedure::PrimitiveProcedure(
        std::string name, std::function<Datum(const std::vector<Datum>&)> function)
        : ProcedureDatum(Datum_Type::D_Primitive), name(std::move(name)),
          function(std::move(function)) {}
    EvalResult PrimitiveProcedure::apply(const std::vector<Datum>& arguments, Env&) const
    {
        // TODO Evaluation: validate arguments and invoke the primitive.
        if(!function) throw std::runtime_error("primitive has no implementation: " + name);
        return EvalResult{function(arguments)};
    }

    ClosureProcedure::ClosureProcedure(std::vector<std::string> parameters,
                                       std::optional<std::string> rest_parameter,
                                       std::vector<ASTNode> body,
                                       std::shared_ptr<Env> captured_environment)
        : ProcedureDatum(Datum_Type::D_Closure), parameters(std::move(parameters)),
          rest_parameter(std::move(rest_parameter)), body(std::move(body)),
          captured_environment(std::move(captured_environment)) {}
    EvalResult ClosureProcedure::apply(const std::vector<Datum>& arguments, Env&) const
    {
        // TODO Evaluation: bind arguments in the captured lexical environment.
        const std::size_t fixed_count{parameters.size()};
        if(arguments.size() < fixed_count || (rest_parameter == std::nullopt && arguments.size() != fixed_count)) throw std::runtime_error("wrong number of arguments");
        if(captured_environment == nullptr) throw std::runtime_error("closure has no captured environment");
        auto call_environment{std::make_shared<Env>(captured_environment)};
        for(std::size_t i = 0; i < fixed_count; ++i) call_environment->add(arguments[i]);
        
        if(rest_parameter){
            Datum_Utility::Datum rest{NilAccessor::nil_datum()};
            for(std::size_t i = arguments.size(); i > fixed_count; --i){
                rest = Datum_Utility::Datum(new PairDatum({arguments[i - 1], std::move(rest)}));
            }
            call_environment->add(std::move(rest));
        }

        if(body.empty()) throw std::runtime_error("closure has no body");

        for(std::size_t i = 0; i + 1 < body.size(); ++i){
            (void)Evaluator::evaluate(*body[i].get(), *call_environment, false);
        }
        Datum_Utility::Datum result{Evaluator::evaluate(*body.back().get(), *call_environment, false)};
        return EvalResult{std::move(result)};
    }

    Datum evaluate(const ASTNodeBase& node, Env& env, bool tail_position)
    {
        // TODO Evaluation: evaluate an AST, including tail calls if implemented.
        EvalResult result{node.eval(env, tail_position)};
        if(auto* value = std::get_if<Datum_Utility::Datum>(&result.result)){
            return *value;
        }

        TailCall call{std::get<TailCall>(std::move(result.result))};

        if(call.environment == nullptr) throw std::runtime_error("Tail call has no environment");

        return apply(call.procedure, call.arguments, *call.environment);
    }

    Datum apply(const Datum& procedure, const std::vector<Datum>& arguments, Env& env)
    {
        // TODO Evaluation: validate and invoke a procedure.
        //TailCall 在尾位置调用过程
        Datum_Utility::Datum current_procedure{procedure};
        std::vector<Datum_Utility::Datum> current_arguments{arguments};
        Env* current_environment{&env};
        std::shared_ptr<Env> owned_environment;
        while(true){
            const Datum_Type type{current_procedure.getType()};
            if(type != Datum_Type::D_Primitive && type != Datum_Type::D_Closure) throw std::runtime_error("attempt to call a non-procedure");
            auto procedure_object{std::static_pointer_cast<ProcedureDatum>(current_procedure.base)};
            EvalResult result{procedure_object->apply(current_arguments, *current_environment)};
            if(auto* value = std::get_if<Datum_Utility::Datum>(&result.result)) return *value;

            TailCall next{std::get<TailCall>(std::move(result.result))};
            if(next.environment == nullptr) throw std::runtime_error("Tail call has no environment");
            current_procedure = std::move(next.procedure);
            current_arguments = std::move(next.arguments);
            owned_environment = std::move(next.environment);
            current_environment = owned_environment.get();
        }
    }

    std::shared_ptr<Env> make_global_environment(CompileEnv& compile_environment)
    {
        // TODO Evaluation: install primitive names and values in matching slots.
        auto global_environment{std::make_shared<Env>()};
        auto install = [&](const std::string& name, std::function<Datum_Utility::Datum(const std::vector<Datum_Utility::Datum>&)> implementation){
            compile_environment.add(name);
            auto primitive{std::make_shared<PrimitiveProcedure>(name, std::move(implementation))};
            global_environment->add(Datum_Utility::Datum(std::move(primitive)));
        };

        //1.+,-,*,/
        install("+", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            ExactNumber result{0, 1};
            for(const auto& argument : arguments){
                result = add_numbers(result, exact_number(argument));
                result = exact_number(make_number(result));//约分,范围检查
            }
            return make_number(result);
        });
        install("*", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            ExactNumber result{1 ,1};
            for(const auto& argument : arguments){
                result = multiply_numbers(result, exact_number(argument));
                result = exact_number(make_number(result));
            }
            return make_number(result);
        });
        install("-", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            if(arguments.empty()) throw std::runtime_error("- expects at least one argument");
            ExactNumber result{exact_number(arguments[0])};
            if(arguments.size() == 1){
                result.numerator = -result.numerator;
                return make_number(normalize(result));
            }
            for(std::size_t i = 1; i < arguments.size(); ++i){
                result = substract_numbers(result, exact_number(arguments[i]));
                result = exact_number(make_number(result));
            }
            return make_number(result);
        });
        install("/", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            if(arguments.empty()) throw std::runtime_error("/ expects at least one argument");
            ExactNumber result(exact_number(arguments[0]));
            if(arguments.size() == 1){
                if(result.numerator == 0) throw std::runtime_error("division by zero");
                result = normalize({result.denominator, result.numerator});
                return make_number(result);
            }
            for(size_t i = 1; i < arguments.size(); ++i){
                result = divide_numbers(result, exact_number(arguments[i]));
                result = exact_number(make_number(result));
            }
            return make_number(result);
        });

        //2.比较过程
        auto register_comparison = [&](const std::string& name, NumericComparison comparison){
            install(name, [comparison, name](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
                require_at_least(arguments, 2, name);
                for(std::size_t i = 1; i < arguments.size(); ++i){
                    const auto left{exact_number(arguments[i - 1])};
                    const auto right{exact_number(arguments[i])};
                    if(!compare_exact(left, right, comparison)) return make_boolean(false);
                }
                return make_boolean(true); 
            });
        };
        register_comparison("=", NumericComparison::equal);
        register_comparison("<", NumericComparison::less);
        register_comparison(">", NumericComparison::greater);
        register_comparison("<=", NumericComparison::less_equal);
        register_comparison(">=", NumericComparison::greater_equal);

        //cons接受两个参数，创建一个pair
        install("cons", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 2, "cons");
            return Datum_Utility::Datum(new Datum_Utility::PairDatum({arguments[0], arguments[1]}));
        });
        //car取pair的第一个值
        install("car", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "car");
            if(arguments[0].getType() != Datum_Utility::Datum_Type::D_Pair) throw std::runtime_error("car expects a pair");
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(arguments[0].base)};
            return pair->value.first;
        });
        //cdr取pair的第二个值
        install("cdr", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "crd");
            if(arguments[0].getType() != Datum_Utility::Datum_Type::D_Pair) throw std::runtime_error("cdr expects a pair");
            auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(arguments[0].base)};
            return pair->value.second;
        });
        //list,接受任意数量的参数，把它们组成以NIL结尾的列表
        install("list", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            Datum_Utility::Datum result{Datum_Utility::NilAccessor::nil_datum()};
            for(size_t i = arguments.size(); i > 0; --i){
                result = Datum_Utility::Datum(new Datum_Utility::PairDatum({arguments[i - 1], std::move(result)}));
            }
            return result;
        });


        //检查参数的Datum_Type是否和expected相同
        auto register_type_predicate = [&](const std::string& name, Datum_Utility::Datum_Type expected){
            install(name, [name, expected](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
                require_exact(arguments, 1, name);
                return make_boolean(arguments[0].getType() == expected);
            });
        };
        register_type_predicate("pair?", Datum_Utility::Datum_Type::D_Pair);
        register_type_predicate("null?", Datum_Utility::Datum_Type::D_NIL);
        register_type_predicate("boolean?", Datum_Utility::Datum_Type::D_Boolean);
        register_type_predicate("symbol?", Datum_Utility::Datum_Type::D_Symbol);

        install("number?", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "number?");
            const auto type{arguments[0].getType()};
            return make_boolean(type == Datum_Utility::Datum_Type::D_Integer || type == Datum_Utility::Datum_Type::D_Rational);
        });
        install("not", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "not");

            const auto& value{arguments[0]};
            const bool is_false{(value.getType() == Datum_Utility::Datum_Type::D_Boolean) && (!std::static_pointer_cast<Datum_Utility::BooleanDatum>(value.base)->value)};
            return make_boolean(is_false);
        });
        install("list?", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "list?");
            Datum_Utility::Datum current{arguments[0]};
            while(current.getType() == Datum_Utility::Datum_Type::D_Pair){
                auto pair{std::static_pointer_cast<Datum_Utility::PairDatum>(current.base)};
                current = pair->value.second;
            }
            return make_boolean(current.getType() == Datum_Utility::Datum_Type::D_NIL);
        });

        install("eq?", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 2, "eq?");
            return make_boolean(eq_value(arguments[0], arguments[1]));
        });
        install("equal?", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 2, "equal?");
            return make_boolean(equal_value(arguments[0], arguments[1]));
        });

        //write把参数交给Datum自己的输出函数，并返回Void
        install("write", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 1, "write");
            arguments[0].base->write(std::cout);
            return Datum_Utility::Datum(new Datum_Utility::VoidDatum());
        });

        //newline不接受参数，输出换行，返回Void
        install("newline", [](const std::vector<Datum_Utility::Datum>& arguments)->Datum_Utility::Datum{
            require_exact(arguments, 0, "newline");
            std::cout << '\n';
            return Datum_Utility::Datum(new Datum_Utility::VoidDatum());
        });

        return global_environment;
    }
}
