#include <yarn_spinner.pb.h>
#include <yarn_vm.h>

#include <unordered_map>
#include <sstream>

#ifdef YARN_SERIALIZATION_JSON
#include <fstream>
#include <json.hpp>

namespace nlohmann
{
    template<>
    struct adl_serializer<std::mt19937>
    {
        static void to_json(json& js, const std::mt19937& generator)
        {
            std::stringstream sstr;
            sstr << generator;
            js["generator"] = sstr.str();
        }

        static void from_json(const json& js, std::mt19937& generator)
        {
            const std::string& generatorStr = js["generator"].get<std::string>();
            std::istringstream sstr(generatorStr);
            sstr >> generator;
        }
    };

    template<>
    struct adl_serializer<Yarn::Operand>
    {
        static void to_json(json& js, const Yarn::Operand& op)
        {
            if (has_bool_value(op))
            {
                js = { {"value", get_bool_value(op)}, {"type", "bool"} };
            }

            else if (has_float_value(op))
            {
                js = { {"value", get_float_value(op)}, {"type", "float"} };
            }

            else if (has_string_value(op))
            {
                js = { {"value", get_string_value(op)}, {"type", "string"} };
            }

            else js = { {"value", "UNDEFINED"}, {"type", "UNDEFINED"} };
        }

        static void from_json(const json& j, Yarn::Operand& opt)
        {
            const std::string& typestr = j["type"].get<std::string>();

            if (typestr == "float")
            {
                opt.value = j["value"].get<float>();
            }
            else if (typestr == "string")
            {
                opt.value = (j["value"].get<std::string>());
            }
            else if (typestr == "bool")
            {
                opt.value = (j["value"].get<bool>());
            }
            else
            {
            }
        }
    };
}

namespace Yarn
{
    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Yarn::YarnVMSerializableBase::Settings, randomSeed, enableExceptions);
    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Yarn::YarnVMSerializableBase::Line, id, substitutions);
    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Yarn::YarnVMSerializableBase::Option, line, destination, enabled);
    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Yarn::YarnVMSerializableBase::SaliencyOption, saliency, destination, contentID);

    NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(
        YarnVMSerializableBase,
        currentOptionsList,
        saliencyOpts,
        variableStack,
        returnStack,
        variableStorage,
        generator,
        instructionPointer,
        runningState,
        settings,
        time,
        waitUntilTime,
        yarncFile,
        saliencyOptionSelected,
        currentNodeName
    );

    NLOHMANN_DEFINE_DERIVED_TYPE_NON_INTRUSIVE(Yarn::YarnVM, Yarn::YarnVMSerializableBase);
}


namespace Yarn
{
    inline void to_json(nlohmann::json& j, const Yarn::YarnVM::ExecutionStack& p)
    {
        j = p.to_json();
    }

    inline void from_json(const nlohmann::json& j, Yarn::YarnVM::ExecutionStack& p)
    {
        p.from_json(j);
    }

    inline void to_json(nlohmann::json& j, const Yarn::YarnVM::ReturnStack& p)
    {
        j = p.to_json();
    }

    inline void from_json(const nlohmann::json& j, Yarn::YarnVM::ReturnStack& p)
    {
        p.from_json(j);
    }
}

#endif


/// write all variables, types, and values to an ostream as key:value pairs, one variable per line
std::ostream& operator<<(std::ostream& str, const Yarn::Operand& op)
{
    if (has_bool_value(op))
    {
        str << get_bool_value(op);
    }
    else if (has_float_value(op))
    {
        str << get_float_value(op);
    }
    else if (has_string_value(op))
    {
        str << get_string_value(op);
    }
    else
    {
        // this should never happen
        str << "UNDEFINED";
    }

    return str;
}

#if 0
struct StaticContext
{
    StaticContext() {}
    ~StaticContext() { google::protobuf::ShutdownProtobufLibrary(); }
};
#endif

using namespace Yarn;

unsigned int YarnVM::visitedCount(const std::string& node)
{
    const std::string& nodeTrackerVariable = "$Yarn.Internal.Visiting." + node;

    auto it = this->variableStorage.find(nodeTrackerVariable);

    if (it == variableStorage.end())
    {
        return 0;
    }

    assert(has_float_value(it->second));

    return get_float_value(it->second);
}

void YarnVM::selectOption(const Option& option)
{
    runningState = RUNNING;

    Yarn::Operand op;
    op.value = ((float)option.destination);  // why is this necessary, exactly?  Now that we set the instruction directly below.
    variableStack.push(op);

    currentOptionsList.clear();

    assert(currentNode);

    setInstruction(option.destination);
}

void YarnVM::selectNoOption()
{
    runningState = Yarn::YarnVM::RUNNING;
    currentOptionsList.clear();

    // if no option is selected then push a false onto the stack, and we will jump over the options to the next block
    // https://github.com/YarnSpinnerTool/YarnSpinner/blob/main/YarnSpinner/VirtualMachine.cs

    Yarn::Operand pushFalse;
    pushFalse.value = false;

    variableStack.push(pushFalse);
}

void YarnVM::selectOption(int selection)
{
    if (selection >= currentOptionsList.size())
    {
        YARN_EXCEPTION("Invalid option selected");
    }

    selectOption(currentOptionsList[selection]);
}

const Yarn::Instruction& YarnVM::advance()
{
    if (runningState == STOPPED)
    {
        YARN_EXCEPTION("advance() called for next instruction when program is stopped");
    }

    if (currentNode)
    {
        if (currentNode->instructions.size() > (instructionPointer + 1))
        {
            instructionPointer++;
        }
        else
        {
            YARN_EXCEPTION("nextInstruction() called when current node has no more instructions");
        }
    }
    else
    {
        YARN_EXCEPTION("Current Node is nullptr in nextInstruction()");
    }

    return currentInstruction();
}

void YarnVM::populateFuncs()
{
    functions["Number.Add"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (a + b);

        return rval;
    };

    functions["Number.Minus"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (a - b);

        return rval;
    };

    functions["Number.Multiply"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (a * b);

        return rval;
    };

    functions["Number.Divide"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (a / b);

        return rval;
    };

    functions["Number.Modulo"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (std::fmod(a, b));

        return rval;
    };

    functions["Number.LessThan"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a < b);

        return rval;
    };

    functions["Number.EqualTo"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a == b);

        return rval;
    };

    functions["Number.GreaterThan"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a > b);

        return rval;
    };

    functions["Number.GreaterThanOrEqualTo"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a >= b);

        return rval;
    };

    functions["Number.LessThanOrEqualTo"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a <= b);

        return rval;
    };

    functions["Bool.And"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        bool a = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        bool b = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a && b);

        return rval;
    };

    functions["Bool.Or"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        bool a = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        bool b = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a || b);

        return rval;
    };

    functions["Bool.Xor"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        bool b = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();
        bool a = get_bool_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (bool)(a != b); // cmp : was && -- I'm assuming I did a copy paste fail, and I'm assuming that we want logical xor and not bitwise here

        return rval;
    };

    functions["Bool.Not"] = [](YarnVM& yarn, int parameters)->Yarn::Operand
    {
        Yarn::Operand rval;

        rval.value = (bool)(!get_bool_value(yarn.variableStack.top()));

        yarn.variableStack.pop();

        return rval;
    };

    /*
    visited(string node_name)
    visited returns a boolean value of true if the node with the title of node_name has been entered and exited at least once before, otherwise returns false.
    Will also return false if node_name doesn't match a node in project.
    */
    YARN_FUNC("visited")
    {
        Yarn::Operand rval;

        assert(parameters == 1);

        const std::string& node = get_string_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        unsigned int visitedCount = yarn.visitedCount(node);

        rval.value = (bool)(visitedCount > 0);

        return rval;
    };

    /*
    visited_count(string node_name)
    visted_count returns a number value of the number of times the node with the title of node_name has been entered and exited, otherwise returns 0.
    Will also return 0 if node_name doesn't match a node in project.
    */
    YARN_FUNC("visited_count")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        const std::string& node = get_string_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        unsigned int visitedCount = yarn.visitedCount(node);

        rval.value = (float)(visitedCount);

        return rval;
    };

    /*
    random()
    random returns a uniform random number between 0 and 1 each time you call it.
    */
    YARN_FUNC("random")
    {
        assert(parameters == 0);

        Yarn::Operand rval;

        std::uniform_real_distribution<float> distribution(0.0f, 1.0f);

        rval.value = (float)(distribution(yarn.generator));

        return rval;
    };

    /*
    random_range(number a, number b)
    random_range returns a uniform random integer between a and b, inclusive.
    */
    YARN_FUNC("random_range")
    {
        assert(parameters == 2);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        std::uniform_int_distribution<> distribution(a, b);

        assert(a <= b);

        rval.value = (float)(distribution(yarn.generator));

        return rval;
    };

    /*
    random_range_float(number a, number b)
    random_range_float works the same way as random_range in Yarn Spinner 3.3: it rounds a and b to whole numbers, and returns a random whole number between them, inclusive.
   */
    YARN_FUNC("random_range_float")
    {
        /*
        ///\todo copy pasted from random_range directly per the documentation -- but.... what????
        */

        assert(parameters == 2);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float a = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        std::uniform_int_distribution<> distribution(a, b);

        assert(a <= b);

        rval.value = (float)(distribution(yarn.generator));

        return rval;
    };

    /*
    dice(number sides)
    dice returns a random integer between 1 and sides, inclusive.
    For example, dice(6) returns a number between 1 and 6, just like rolling a six-sided die.
    */
    YARN_FUNC("dice")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float sides = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        std::uniform_int_distribution<> distribution(1, sides);

        assert(sides > 0);

        rval.value = (float)(distribution(yarn.generator));

        return rval;
    };

    /*
    round(number n)
    round rounds n to the nearest integer.
    */
    YARN_FUNC("round")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (float)(std::round(b));

        return rval;
    };

    /*
    round_places(number n, number places)
    round_places rounds n to the nearest number with places decimal points.
    */
    YARN_FUNC("round_places")
    {
        assert(parameters == 2);

        Yarn::Operand rval;

        float places = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float n = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        int scale = 1;
        for (int i = 0; i < places; i++)
        {
            scale *= 10;
        }

        auto downscale = 1. / scale;

        auto tmp = std::round(n * scale);

        auto tmp2 = tmp * downscale;

        rval.value = (float)(tmp2);

        return rval;
    };

    /*
    floor(number n)
    floor rounds n down to the nearest integer, towards negative infinity.
    */
    YARN_FUNC("floor")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (float)(std::floor(b));

        return rval;
    };

    /*
    ceil(number n)
    ceil rounds n up to the nearest integer, towards positive infinity
    */
    YARN_FUNC("ceil")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (float)(std::ceil(b));

        return rval;
    };

    /*
    inc(number n)
    inc rounds n up to the nearest integer. If n is already an integer, inc returns n+1.
    */
    YARN_FUNC("inc")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float ceilb = std::ceil(b);

        rval.value = (float)(ceilb == b ? ceilb + 1.f : ceilb);

        return rval;
    };

    /*
    dec(number n)
    dec rounds n down to the nearest integer. If n is already an integer, dec returns n-1.
    */
    YARN_FUNC("dec")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float ceilb = std::floor(b);

        rval.value = (float)(ceilb == b ? ceilb - 1.f : ceilb);

        return rval;
    };

    /*
    decimal(number n)
    decimal returns the decimal portion of n. This will always be a number between 0 and 1. For example, decimal(4.51) will return 0.51.
    */
    YARN_FUNC("decimal")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        float tmp = 0.f;
        rval.value = (float)(std::modf(b, &tmp));

        return rval;
    };

    /*
    int(number n)
    int rounds n down to the nearest integer, towards zero
    */
    YARN_FUNC("int")
    {
        assert(parameters == 1);

        Yarn::Operand rval;

        float b = get_float_value(yarn.variableStack.top());
        yarn.variableStack.pop();

        rval.value = (float)(std::trunc(b));

        return rval;
    };
}

void YarnVM::setTime(long long timeIn)
{
    time = timeIn;

    // check if sleep time is expired
    if (runningState == ASLEEP && (time >= waitUntilTime))
    {
        runningState = RUNNING;
    }
}

const Yarn::Instruction& YarnVM::currentInstruction()
{
    assert(currentNode);
    auto instructionCtNode = currentNode->instructions.size();
    assert(instructionCtNode > (instructionPointer));

    return currentNode->instructions[instructionPointer];
}

void YarnVM::setInstruction(std::int32_t instruction)
{
    if (!currentNode)
    {
        YARN_EXCEPTION("current node is null in setInstruction()");
    }

    if (instruction >= currentNode->instructions.size())
    {
        YARN_EXCEPTION("Invalid instruction pointer parameter for setInstruction()");
    }

    instructionPointer = instruction;
}


YarnVMSerializableBase::YarnVMSerializableBase(const Settings& setts)
: settings(setts),
  generator(setts.randomSeed)
{

}

YarnVM::YarnVM(const YarnVM::Settings& setts)
    : YarnVMSerializableBase(setts)
{
    //static StaticContext sc;

    populateFuncs();

    // YarnSpinner's preferred default saliency strategy
    setSaliencyRandomBestLeastRecent();
}

void YarnVM::incrementNodeVisitedCount(const std::string& node)
{
    const std::string& nodeTrackerVariable = "$Yarn.Internal.Visiting." + node;

    // the compiler generates a default for visited counts when they're used but the increment is handled by the VM
    // if (variableStorage.contains(nodeTrackerVariable)) -- ok see tests/node_group.yarn :: this fails to work when visited_count is in the header of a node group node
    // then we try and look up the variable and return 0, so the content we want never runs.
    // solution is to just always run the node counts, this hurts nothing

    {
        auto& countOp = this->variableStorage[nodeTrackerVariable];

        //assert(has_float_value(countOp));

        float counterValue = 1.f;

        if (has_float_value(countOp))
        {
            counterValue += get_float_value(countOp);
        }

        countOp.value = counterValue;
    }
}

// official Yarn Spinner increments the node visited counter on node exits --
// we will increment on a stop instruction unconditionally
// but when execution should continue and we switch to a new node we will use the instruction that got us there as a proxy
// we have cases like deserialization and detours and smart variable returns that shouldn't count
// but when we jump to a new node or return from a detour this should increment the counter
bool shouldIncrementCounter(const Yarn::Instruction& instruction)
{
    return std::holds_alternative<Yarn::Instruction::ReturnInstruction>(instruction.InstructionType) ||
        std::holds_alternative<Yarn::Instruction::RunNodeInstruction>(instruction.InstructionType) ||
        std::holds_alternative<Yarn::Instruction::PeekAndRunNodeInstruction>(instruction.InstructionType);
}


bool YarnVM::loadNode(const std::string& node, std::size_t instruction)
{
    // node not found check
    if (program.nodes.find(node) == program.nodes.end())
    {
        // don't always throw because we can have nodes with no lines that get left out of the compile (emits warning)
        //YARN_EXCEPTION("loadNode() failure : node not found : " + node);
        return false;
    }

    const Yarn::Node& nodeRef = program.nodes.at(node);

    // increment visited tracking counter when we exit the node (a proper exit, not suspended execution for a detour or smart variable)
    ///\todo this will increment internal nodes like smart variables and stuff too.  i think that's fine though?
    if (currentNode && ((this->instructionPointer >= this->currentNode->instructions.size()) || shouldIncrementCounter(this->currentInstruction())))
    {
        incrementNodeVisitedCount(currentNode->name.value());
    }

    const Yarn::Node* prevNode = currentNode;
    currentNode = &nodeRef;
    instructionPointer = instruction;

    runningState = RUNNING;

    assert(this->currentNode->name.has_value());

    this->currentNodeName = std::string_view(currentNode->name.value());

    ///\todo this will pick up detours, node group hubs, and smart variable context switches
    if (callbacks) callbacks->onChangeNode(prevNode, currentNode);

    return true;
}


bool YarnVM::loadProgram(const std::string& yarncFileIn)
{
    yarncFile = yarncFileIn;

    std::vector<std::byte> programBytes;

    {// file -> buffer.  ///\todo :: probably fine but we are inducing a full file read and deserialization whenever we fire a script.  ability to (pre)cache?

        std::ifstream is(yarncFile, std::ios::binary | std::ios::in | std::ios::ate);

        assert(is.is_open());

        std::size_t totalBytes = is.tellg();

        is.seekg(is.beg);

        programBytes.resize(totalBytes);

        is.read((char*)programBytes.data(), totalBytes);

        is.close();
    }

    this->program = std::move(spb::pb::deserialize<Yarn::Program>(programBytes));

#if 0 // old behavior : clear and reset the ENTIRE variable state to be the program's initial values -- essentially a clean start on a module load
    this->variableStorage = std::unordered_map<std::string, Yarn::Operand>(program.initial_values.begin(), program.initial_values.end());
#else
    // new behavior : apply the module's starting variables if they aren't already defined in the variable storage
    // this preserves all existing variable state between module runs such as yarn internals (once variables) and so on
    // In my game, we use a module-per-dialog-tree for modularity, and each time you interact with the character is a new instance of the module
    // If we use the old behavior all 'once' variables, other yarn internals, and variables meant to be global gameplay variables get reset
    // we could use the yarn callbacks in the app to have mode fine grained control over what variables we filter out or persist between modules
    // eg we could have it preserve any g_* global variables and yarn internal variables and clear everything else out
    // for now, 'persist everything but add the new stuff' is the safest default IMO

    const auto& initials = program.initial_values;

    for (const auto& kv : initials)
    {
        if (!variableStorage.contains(kv.first))
        {
            variableStorage.insert(kv);
        }
    }

#endif

    return true;
}

#ifdef YARN_SERIALIZATION_JSON

void YarnVM::fromJS(const nlohmann::json& js)
{
    YarnVMSerializableBase& dataBase = *this;
    dataBase = js;

    this->loadProgram(dataBase.yarncFile);
    this->loadNode(std::string(dataBase.currentNodeName), dataBase.instructionPointer); // - load node resets the IP - just override it with the loaded value here

    if (this->runningState == AWAITING_INPUT)
    {
        if (callbacks) callbacks->onPresentOptions(this->currentOptionsList);
    }
}

nlohmann::json YarnVM::toJS() const
{
    const YarnVMSerializableBase& dataBase = *this;
    nlohmann::json rval = dataBase;

    return rval;
}

nlohmann::json Yarn::YarnVM::ExecutionStack::to_json() const
{
    return nlohmann::json(this->c);
}

void Yarn::YarnVM::ExecutionStack::from_json(const nlohmann::json& js)
{
    this->c = js.get<YarnVM::ExecutionStack::container_type>();
}

nlohmann::json Yarn::YarnVM::ReturnStack::to_json() const
{
    return nlohmann::json(this->c);
}

void Yarn::YarnVM::ReturnStack::from_json(const nlohmann::json& js)
{
    this->c = js.get<YarnVM::ReturnStack::container_type>();
}

#endif
