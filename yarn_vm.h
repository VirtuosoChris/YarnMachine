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
// There may be some built-in functions or small features not supported yet as a WIP detailed below but most things should work correctly!


/**** todos  ****/
///\todo Group serializable VM state together into one struct for style/readability
///\todo We've updated our existing language subset to the most recent yarnc and yarn.proto / language definition -- but we don't support all the new Yarn language features yet

// additional test cases:
// do we handle 'no options enabled' dialog? https://yarnspinner.dev/docs/yarn/02-fundamentals/06-flow-control/
// we don't handle 'once' syntax correctly because we don't store the yarn.internal.once variables -- user callback or built-in as best solution?  https://yarnspinner.dev/docs/yarn/02-fundamentals/07-once/
// support custom saliency strategy
// test saliency "once" (line groups)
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

#if 0
YarnSpinner built in saliency strategies
First(select the first item that can run)
Best(select the most salient)
Best Least Recently Viewed(prioritise salient content that hasn’t been seen recently)
Random Best Least Recently Viewed(like above, with some randomization)
Random(completely random selection; in Yarn Spinner for Godot and Try Yarn Spinner only)

Try Yarn Spinner supports these:

<<set_saliency first>>
<<set_saliency random>>
<<set_saliency best>>
<<set_saliency best_least_recent>>
<<set_saliency random_best_least_recent >>

We could add a built-in as well

#endif


#include <functional>
#include <iostream>
#include <random>
#include <stack>
#include <set>

#include <yarn_spinner.pb.h>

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

struct YarnVM
{
    /// settings passed into constructor of YarnVM
    struct Settings
    {
        std::mt19937::result_type randomSeed = std::mt19937::default_seed;
        bool enableExceptions = true;
    };

    /// A Line of Dialog
    struct Line
    {
        std::string id; ///< unique identifier for the line - actual text and metadata are stored in lines database object & retrieved from there
        std::vector<Yarn::Operand> substitutions;
    };

    /// Dialog option presented to the user
    struct Option
    {
        Line line;
        int32_t destination;     ///< jump destination if this option is selected
        bool  enabled;
    };

    /// Variable stack used by the VM
    class ExecutionStack : public std::stack <Yarn::Operand>
    {
    public:

#ifdef YARN_SERIALIZATION_JSON
        nlohmann::json to_json() const;
        void from_json(const nlohmann::json& js);
#endif
    };

    typedef std::pair<std::string, std::size_t> ReturnLocation;

    class ReturnStack : public std::stack <Yarn::YarnVM::ReturnLocation>
    {
    public:
#ifdef YARN_SERIALIZATION_JSON
       // nlohmann::json to_json() const;
       // void from_json(const nlohmann::json& js);
#endif
    };


    struct SaliencyOption
    {
        std::uint32_t saliency = 0;
        std::uint32_t destination = 0;
        std::string   contentID;

#if 0
        bool operator==(const SaliencyOption& opt) const
        {
            return saliency == opt.saliency;
        }

        auto operator<=>(const SaliencyOption& opt) const
        {
            return saliency <=> opt.saliency;
        }
#endif
    };


    typedef std::function<const SaliencyOption& (std::vector<SaliencyOption>&)> SaliencyStrategy;
    typedef std::function<Yarn::Operand(YarnVM& yarn, int parameterCount)> YarnFunction;
    typedef std::vector<Option> OptionsList;

    //typedef std::set<SaliencyOption, std::greater<SaliencyOption> > SaliencySet;

    /// Current State of the VM
    enum RunningState { RUNNING, STOPPED, AWAITING_INPUT, ASLEEP};

    #define YARN_FUNC(x) functions[ x ] = [](YarnVM& yarn, int parameters)->Yarn::Operand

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

    /// --- VM state members which are serializable! ---

    OptionsList currentOptionsList;

    std::vector<SaliencyOption> saliencyOpts; ///\todo serialize me

    ExecutionStack variableStack;
    ReturnStack returnStack;            ///\todo serialize me

    std::unordered_map<std::string, Yarn::Operand> variableStorage; // outside of node group saliency, the compiler generates the node jumps to evaluate smart variables already.  if this ever changes we'll need to encapsulate variable evaluation instead of accessing the symbol table directly

    // https://stackoverflow.com/questions/27727012/c-stdmt19937-and-rng-state-save-load-portability
    // we want to be able to serialize / deserialize the rng state and continue deterministically
    // this means we can't use std::default_random_engine for the generator since this is implementation defined.
    std::mt19937 generator;

    std::size_t instructionPointer = 0;

    RunningState runningState = STOPPED;

    Settings settings;

    long long time = 0;
    long long waitUntilTime = 0;

    std::string yarncFile;

    // --- the following members are not directly serializable but store some derived properties

    const Yarn::Node* currentNode = nullptr;

    // --- The following members are NOT part of the serializable state! ---
    // c++ callbacks and function tables are to be populated directly by the client / game code
    // the program is derived from the yarnc filename in the deserialization function

    SaliencyStrategy saliencyStrategy;

    std::unordered_map<std::string, YarnFunction> functions;
    YarnCallbacks* callbacks = nullptr;
    Yarn::Program program;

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

    void processInstruction(const Yarn::Instruction& instruction);

    const Yarn::Instruction& currentInstruction();

    void setInstruction(std::int32_t instruction);

    const Yarn::Instruction& advance(); ///< advance the instruction pointer and return the next instruction

    unsigned int visitedCount(const std::string& node); ///< how many times has a node been entered/exited during execution

    Yarn::Operand evaluateSmartVariable(const std::string& varName);         ///< Runs a mini execution loop - jumps to node and runs until we hit a return
    Yarn::Operand evaluateSmartVariable(const std::string_view& varName);    ///< Runs a mini execution loop - jumps to node and runs until we hit a return

    void setSaliencyFirst();
    void setSaliencyRandom();
    void setSaliencyBest();
    void setSaliencyBestLeastRecent();
    void setSaliencyRandomBestLeastRecent();

#ifdef YARN_SERIALIZATION_JSON

    /// deserializes the static state of the VM from a json input.
    /// loads the node, which causes the node change callback to fire
    /// if we were in an awaiting input state, we fire the callback to present options
    void fromJS(const nlohmann::json& js);

    nlohmann::json toJS() const;

#endif

  protected: // internal helper methods

    std::map<std::string, std::uint32_t> saliencyOptionSelected;

    void populateFuncs();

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

