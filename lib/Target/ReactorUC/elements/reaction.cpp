//
// Created by tanneberger on 5/4/26.
//

#include "rflow-mlir/Target/ReactorUC/elements/reaction.hpp"

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/Verifier.h"

#include <format>
#include <string>

auto CodeGenReaction::generate_struct(llvm::raw_ostream &stream)
    -> code_gen_status
{

    // auto status = this->convert_to_c(reaction_op_.getRegion(),
    // reaction_op_.getContext(), stream); assert(status == SUCCESS);

    stream << std::format(
        "LF_DEFINE_REACTION_STRUCT({}, {}, {})\n",
        reactor_name_,
        reaction_name_,
        effect_size_);
    return SUCCESS;
}

auto CodeGenReaction::generate_constructor(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_DEFINE_REACTION_BODY(Reactor_{}, {})",
        reactor_name_,
        reaction_name_)
           << " {\n";
    stream << "    "
           << std::format("LF_SCOPE_SELF(Reactor_{});\n", reactor_name_);
    stream << "    LF_SCOPE_ENV();\n";

    for (auto input : triggers_) {
        switch (input.type) {
        case PORT:
            stream << std::format(
                "    LF_SCOPE_PORT({}, {})\n",
                reactor_name_,
                input.name);
            break;
        case ACTION:
            stream << std::format(
                "    LF_SCOPE_ACTION({}, {})\n",
                reactor_name_,
                input.name);
            break;
        case TIMER:
            stream << std::format(
                "    LF_SCOPE_TIMER({}, {})\n",
                reactor_name_,
                input.name);
            break;
        case STARTUP:
            stream << std::format(
                "    LF_SCOPE_STARTUP({}, {})\n",
                reactor_name_,
                input.name);
            break;
        }
    }

    stream << "    // Start of the user code\n}\n";

    stream << std::format(
        "LF_DEFINE_REACTION_CTOR({}, {}, 0, NULL, NULL)\n",
        reactor_name_,
        reaction_name_);
    return SUCCESS;
}

auto CodeGenReaction::generate_instantiation(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_REACTION_INSTANCE({}, {})\n",
        reactor_name_,
        reaction_name_);

    return SUCCESS;
}

auto CodeGenReaction::generate_initialization(llvm::raw_ostream &stream)
    -> code_gen_status
{
    stream << std::format(
        "LF_INITIALIZE_REACTION({}, {}, NEVER)\n",
        reactor_name_,
        reaction_name_);
    return SUCCESS;
}

auto CodeGenReaction::generate_dependencies(llvm::raw_ostream &stream)
    -> code_gen_status
{

    for (auto input : triggers_) {
        switch (input.type) {
        case PORT:
            stream << std::format(
                "    LF_PORT_REGISTER_EFFECT(self->{}, self->{})\n",
                input.name,
                reactor_name_);
            break;
        case ACTION:
            stream << std::format(
                "    LF_ACTION_REGISTER_EFFECT(self->{}, self->{})\n",
                input.name,
                reaction_name_);
            break;
        case TIMER:
            stream << std::format(
                "    LF_TIMER_REGISTER_EFFECT(self->{}, self->{})\n",
                input.name,
                reactor_name_);
            break;
        case STARTUP:
            stream << std::format(
                "    LF_STARTUP_REGISTER_EFFECT(self->{}, self->{})\n",
                input.name,
                reactor_name_);
            break;
        }
    }

    for (auto output : sources_) {
        switch (output.type) {
        case PORT:
            stream << std::format(
                "    LF_PORT_REGISTER_SOURCE(self->{}, self->{})\n",
                output.name,
                reactor_name_);
            break;
        case ACTION:
            stream << std::format(
                "    LF_ACTION_REGISTER_SOURCE(self->{}, self->{})\n",
                output.name,
                reactor_name_);
            break;
        case TIMER: break;
        case STARTUP: break;
        }
    }
}
