#pragma once

struct YarnVMSerializableBase
{
    /// Current State of the VM
    enum RunningState { RUNNING, STOPPED, AWAITING_INPUT, ASLEEP };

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

    class ReturnStack : public std::stack <ReturnLocation>
    {
    public:
#ifdef YARN_SERIALIZATION_JSON
        nlohmann::json to_json() const;
        void from_json(const nlohmann::json& js);
#endif
    };

    struct SaliencyOption
    {
        std::uint32_t saliency = 0;
        std::uint32_t destination = 0;
        std::string   contentID;
    };

    typedef std::function<const SaliencyOption& (std::vector<SaliencyOption>&)> SaliencyStrategy;
    typedef std::vector<Option> OptionsList;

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

    std::map<std::string, std::uint32_t> saliencyOptionSelected; // count of # times a saliency strategy picked a particular piece of content (node or line)

    std::string_view currentNodeName;

    YarnVMSerializableBase(const Settings& setts);
    YarnVMSerializableBase() {}
};
