#include "Analyzer.h"
#include "Evaluator.h"
#include "Frame.h"
#include "Reader.h"
#include "Expander.h"

#include <cstdio>
#include <iostream>
#include <memory>
namespace{
    //检查输入里有没有下一个Datum
    bool has_next_datum(Reader::CharStream& input){
        while(input.peek() != EOF){
            const int ch{input.peek()};
            if(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'){
                input.get();
            }
            else if(ch == ';'){
                while(input.peek() != EOF && input.get() != '\n'){}
            }
            else{
                return true;
            }
        }
        return false;
    }
}
int main()
{
    // Bonus: A (proper tail recursion) + D (git history organization)
    // TODO main interactive loop: connect Reader, Analyzer and Evaluation.
    // After Subtask 5, expand each datum before analysis.
    Reader::CharStream input(std::cin);
    Frame::CompileEnv compile_environment;
    Expander::Expander expander;

    std::shared_ptr<Frame::Env> environment;
    try{
        environment = Evaluator::make_global_environment(compile_environment);
    }catch(const std::exception& error){
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }

    while(true){
        std::cout << "schem>" << std::flush;

        if(!has_next_datum(input)) break;
        try{
            Datum_Utility::Datum source{Reader::read_datum(input)};
            auto expanded = expander.expand_top_level(source);

            if (!expanded) {
                continue;
            }

            expander.register_aliases(compile_environment);

            auto ast = Analyzer::analyze(*expanded, compile_environment);
            Datum_Utility::Datum value{
                Evaluator::evaluate(*ast.get(), *environment, true)};

            if(value.getType() != Datum_Utility::Datum_Type::D_Void){
                value.base->write(std::cout);
                std::cout << '\n';
            }
        }catch(const std::exception& error){
                std::cerr << "Error: " << error.what() << '\n';
        }
    }
    return 0;
}
