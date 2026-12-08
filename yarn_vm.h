#pragma once

/**
 * @file yarn_vm.h
 *
 * @brief Yarn Spinner C++ Class for running compiled .yarnc files on a virtual machine
 *
 * @author Chris Pugh
 * Contact: chris@virtuosoengine.com
 *
 * A yarn virtual machine intended to be used with a Yarn Dialogue runner class.
 * This runs a .yarnc file of path provided to the loadProgram() method
 * it has callbacks for different events, such as running a line, running a command, changing nodes, showing options, etc.
 * implementing the callbacks, custom functions, and game commands to the function tables are the responsibility of the client code / dialogue runner
 * pumping the instruction queue is the responsibility of the client code / dialogue runner
 * The VM has built in json (de)serialization methods
 * See the public interface / members below, the base dialogue runner class in yarn_dialogue_runner.h, and the included demo console dialogue runner program in demo.cpp for more
 */

// Now supports the full Yarn language version 3, adding features including:
// - Saliency and Storylets (Node Groups and Line Groups)
// - Smart Variables
// - Detours
// - Once statements
//
// There may be some built-in functions or small features not supported yet as a WIP detailed below or in inline comments but most things should work correctly!

/**** todos  ****/
///\todo quake style console should be factored out and execute command made part of the generic callbacks as an implementation detail.

// additional test cases:
// add test case in the example for custom variable lifecycle management
//
// unimplemented built-in functions
// https://yarnspinner.dev/docs/yarn/02-fundamentals/11-functions/
// -format_invariant(number n)
// - format(string format, value)
//  format returns format with{ 0 } replaced by value.For example, format("Score: {0}", 12) returns Score : 12.
//- string(value), number(value) and bool(value)
// These convert a value to another type.See Logic and Variables.
//
// I forget do we allow accessing line tags / lastline tag?
// Do we support grabbing the node tags or metadata? Node headers its called - I think that's a new feature
// tracking header?
/* -- not sure we're doing / supporting this:
#Controlling attributes for an entire line
Yarn provides markup to let you change attributes for specific parts of a line. In case most of your attributes apply to entire lines (for example, the color of a line), it may be easier to use tags instead.
*/

#include <functional>
#include <iostream>
#include <random>
#include <stack>
#include <set>
#include <unordered_map>
#include <yarn_spinner.pb.h>

///\todo get this header out of the api header to reduce compile times
#ifdef YARN_SERIALIZATION_JSON
#include <json.hpp>
#endif

#define YarnException std::runtime_error

#define YARN_EXCEPTION(x) if (settings.enableExceptions) { throw YarnException( x ); }

std::ostream& operator<<(std::ostream & str, const Yarn::Operand & op);

namespace Yarn
{
    // -- forward declare protobuf generated classes present in the compiled .yarnc
    class Operand;
    class Node;
    class Instruction;
    class Program;


struct YarnVMSerializableBase; // the serializable, pure data execution state of the VM

#include "yarn_vm_serializable_state.h"

struct YarnVM : public YarnVMSerializableBase
{
    #define YARN_FUNC(x) functions[ x ] = [](YarnVM& yarn, int parameters)->Yarn::Operand

    typedef std::function<Yarn::Operand(YarnVM& yarn, int parameterCount)> YarnFunction;

    /// User bindable callbacks available to the VM.
    struct YarnCallbacks
    {
        // -- mandatory implementation by caller --
        virtual void onRunLine(const YarnVM::Line&) = 0;
        virtual void onRunCommand(const std::string&) = 0;
        virtual void onPresentOptions(const OptionsList&) = 0;

        // -- additional helper callbacks, default no-op --

        virtual void onProgramStopped() {};
        virtual void onChangeNode(const Yarn::Node* fromNode, const Yarn::Node* toNode) {};
    };

    void setCallbacks(YarnCallbacks* callbacks)
    {
        this->callbacks = callbacks;
    }

    // --- Public method interface below.  Called by your Dialogue Runner class which owns this VM ---

    YarnVM(const Settings& setts = {});

    bool loadNode(const std::string& node, std::size_t instruction = 0);

    bool loadProgram(const std::string& is);

    void setTime(long long timeIn); ///< for the built in "wait" command.  units are up to the dialogue runner and script

    void incrementTime(long long dt) { setTime(time + dt); }

    void waitUntil(long long t) { waitUntilTime = t; runningState = RunningState::ASLEEP; } ///< for the built in "wait" command.  units are up to the dialogue runner and script

    void setWaitTime(long long t) { waitUntil(time + t); } ///< for the built in "wait" command.  units are up to the dialogue runner and script

    void selectOption(const Option& option);

    void selectOption(int selection);

    // indicate to the VM when options are presented that we are selecting none of the options presented -- sample use case is when every option's condition is false
    void selectNoOption();

    void processInstruction(const Yarn::Instruction& instruction);

    const Yarn::Instruction& currentInstruction();

    void setInstruction(std::int32_t instruction);

    const Yarn::Instruction& advance(); ///< advance the instruction pointer and return the next instruction

    unsigned int visitedCount(const std::string& node); ///< how many times has a node been entered/exited during execution

    Yarn::Operand evaluateSmartVariable(const std::string& varName);
    Yarn::Operand evaluateSmartVariable(const std::string_view& varName);

    void setSaliencyFirst();
    void setSaliencyRandom();
    void setSaliencyBest();
    void setSaliencyBestLeastRecent();
    void setSaliencyRandomBestLeastRecent();

#ifdef YARN_SERIALIZATION_JSON
    void fromJS(const nlohmann::json& js);
    nlohmann::json toJS() const;
#endif

    // --- The following members are NOT part of the serializable state! ---
    // c++ callbacks and function tables are to be populated directly by the client / game code
    // the program is derived from the yarnc filename in the deserialization function

    const Yarn::Node* currentNode = nullptr;

    SaliencyStrategy saliencyStrategy;

    std::unordered_map<std::string, YarnFunction> functions;
    YarnCallbacks* callbacks = nullptr;
    Yarn::Program program;

  protected: // internal helper methods

    void populateFuncs();

    void incrementNodeVisitedCount(const std::string& nodeName);

    // --- individual instruction type handlers for std::visit magic

    void processInstruction(const std::monostate& instruction);
    void processInstruction(const Yarn::Instruction::JumpToInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PeekAndJumpInstruction& instruction);
    void processInstruction(const Yarn::Instruction::RunLineInstruction& instruction);
    void processInstruction(const Yarn::Instruction::RunCommandInstruction& instruction);
    void processInstruction(const Yarn::Instruction::AddOptionInstruction& instruction);
    void processInstruction(const Yarn::Instruction::ShowOptionsInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PushStringInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PushFloatInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PushBoolInstruction& instruction);
    void processInstruction(const Yarn::Instruction::JumpIfFalseInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PopInstruction& instruction);
    void processInstruction(const Yarn::Instruction::CallFunctionInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PushVariableInstruction& instruction);
    void processInstruction(const Yarn::Instruction::StoreVariableInstruction& instruction);
    void processInstruction(const Yarn::Instruction::StopInstruction& instruction);
    void processInstruction(const Yarn::Instruction::RunNodeInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PeekAndRunNodeInstruction& instruction);
    void processInstruction(const Yarn::Instruction::DetourToNodeInstruction& instruction);
    void processInstruction(const Yarn::Instruction::PeekAndDetourToNode& instruction);
    void processInstruction(const Yarn::Instruction::ReturnInstruction& instruction);
    void processInstruction(const Yarn::Instruction::AddSaliencyCandidateInstruction& instruction);
    void processInstruction(const Yarn::Instruction::AddSaliencyCandidateFromNodeInstruction& instruction);
    void processInstruction(const Yarn::Instruction::SelectSaliencyCandidateInstruction& instruction);
};

// -- helper inlines to make the diff / the new syntax from generated simple-protobuf files slightly more legible.  i'm never going to remember "holds alternative".

inline bool has_bool_value(const Yarn::Operand& op)
{
    return std::holds_alternative<bool>(op.value);
}

inline const bool& get_bool_value(const Yarn::Operand& op)
{
    return std::get<bool>(op.value);
}

inline bool has_float_value(const Yarn::Operand& op)
{
    return std::holds_alternative<float>(op.value);
}

inline const float& get_float_value(const Yarn::Operand& op)
{
    return std::get<float>(op.value);
}

inline bool has_string_value(const Yarn::Operand& op)
{
    return std::holds_alternative<std::string>(op.value);
}

inline const std::string get_string_value(const Yarn::Operand& op)
{
    return std::get<std::string>(op.value);
}

} // namespace Yarn
