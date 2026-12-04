#include <yarn_vm.h>
#include <yarn_spinner.pb.h>

using namespace Yarn;

void YarnVM::processInstruction(const Yarn::Instruction& instruction)
{
    if (!currentNode)
    {
        YARN_EXCEPTION("Current node is nullptr in processInstruction()");
    }

    std::size_t pcBefore = this->instructionPointer;

    // std visit magic -- auto visits the correct overload for the specific instruction type efficiently, and fails at compile time if not every case is handled (eg. new instruction added)
    std::visit
    (
        [this](const auto& inst) { this->processInstruction(inst); },
        instruction.InstructionType
    );

    bool isJump = pcBefore != this->instructionPointer;

    if (!isJump && (runningState != STOPPED)) { advance(); }
}

void YarnVM::processInstruction(const std::monostate& instruction)
{
    assert(0 && "should never have a null instruction");
}

void YarnVM::processInstruction(const Yarn::Instruction::JumpToInstruction& instruction)
{
    assert(instruction.destination.has_value());
    setInstruction(instruction.destination.value());
    return;
}

void YarnVM::processInstruction(const Yarn::Instruction::PeekAndJumpInstruction& instruction)
{
    const Yarn::Operand& stackTop = variableStack.top();

    if ((variableStack.size() == 0) || !has_string_value(stackTop))
    {
        YARN_EXCEPTION("Stack top doesn't have a string value in JUMP instruction");
    }

    assert(has_float_value(stackTop));

    uint32_t jumpTo = (uint32_t)get_float_value(stackTop);

    setInstruction(jumpTo);

    return;
}

void YarnVM::processInstruction(const Yarn::Instruction::RunLineInstruction& instruction)
{
    assert(instruction.lineID.has_value());

    int32_t substitutions = instruction.substitutionCount.value_or(0);

    YarnVM::Line l;
    l.id = instruction.lineID.value();

    l.substitutions.reserve(substitutions);

    for (int i = 0; i < substitutions; i++)
    {
        l.substitutions.push_back(variableStack.top());
        variableStack.pop();
    }

    if (callbacks) callbacks->onRunLine(l);
}

void YarnVM::processInstruction(const Yarn::Instruction::RunCommandInstruction& instruction)
{
    assert(instruction.commandText.has_value());

    const std::string& commandText = instruction.commandText.value();

    ///\todo ???? need to apply this
    const uint32_t& substitutions = instruction.substitutionCount.value_or(0);

    for (int i = 0; i < substitutions; i++)
    {
        //l.substitutions.push_back(variableStack.top());
        variableStack.pop();
    }

    if (callbacks) callbacks->onRunCommand(commandText);
}

void YarnVM::processInstruction(const Yarn::Instruction::AddOptionInstruction& instruction)
{
    assert(instruction.destination.has_value());
    assert(instruction.lineID.has_value());

    auto& addopt = instruction;

    bool enabled = true;
    std::vector<Yarn::Operand> substitutions;

    int substitutionsCt = addopt.substitutionCount.value_or(0);

    substitutions.resize(substitutionsCt);

    for (int i = 0; i < substitutionsCt; i++)
    {
        substitutions[i] = variableStack.top();
        variableStack.pop();
    }

    if (addopt.hasCondition.value_or(false))
    {
        Yarn::Operand& top = variableStack.top();

        if (!has_bool_value(top))
        {
            YARN_EXCEPTION("ADD_OPTION: condition on top of stack not convertible to a bool value");
        }

        enabled = get_bool_value(top);
        variableStack.pop();
    }

    Option opt =
    {
        Line {addopt.lineID.value(), substitutions},
        addopt.destination.value(),
        enabled
    };

    currentOptionsList.push_back(opt);
}

void YarnVM::processInstruction(const Yarn::Instruction::ShowOptionsInstruction& instruction)
{
    assert(currentOptionsList.size());

    runningState = AWAITING_INPUT;

    if (callbacks) callbacks->onPresentOptions(currentOptionsList);
}

void YarnVM::processInstruction(const Yarn::Instruction::PushStringInstruction& instruction)
{
    assert(instruction.value.has_value());

    const std::string& s = instruction.value.value();

    Yarn::Operand op;
    op.value = (s);

    variableStack.push(op);
}

void YarnVM::processInstruction(const Yarn::Instruction::PushFloatInstruction& instruction)
{
    assert(instruction.value.has_value());

    Yarn::Operand op;
    op.value = (float)(instruction.value.value());

    variableStack.push(op);
}

void YarnVM::processInstruction(const Yarn::Instruction::PushBoolInstruction& instruction)
{
    assert(instruction.value.has_value());

    Yarn::Operand op;
    op.value = (bool)(instruction.value.value());

    variableStack.push(op);
}

void YarnVM::processInstruction(const Yarn::Instruction::JumpIfFalseInstruction& instruction)
{
    assert(instruction.destination.has_value());

    const Yarn::Operand& top = variableStack.top();

    if (has_bool_value(top) && (get_bool_value(top) == false))
    {
        setInstruction(instruction.destination.value());
    }
}

void YarnVM::processInstruction(const Yarn::Instruction::PopInstruction& instruction)
{
    if (!variableStack.size())
    {
        YARN_EXCEPTION("POP instruction called with 0 stack size");
    }
    variableStack.pop();
}

void YarnVM::processInstruction(const Yarn::Instruction::CallFunctionInstruction& instruction)
{
    assert(instruction.functionName.has_value());

    const std::string& fname = instruction.functionName.value();

    assert(variableStack.size());

    auto operandCt = get_float_value(variableStack.top());

    variableStack.pop();

    if (this->functions.find(fname) == this->functions.end())
    {
        YARN_EXCEPTION("Missing function with identifier : " + fname);
    }

    auto rval = this->functions[fname](*this, operandCt);

    this->variableStack.push(rval);
}

void YarnVM::processInstruction(const Yarn::Instruction::PushVariableInstruction& instruction)
{
    assert(instruction.variableName.has_value());
    variableStack.push(variableStorage[instruction.variableName.value()]);
}

void YarnVM::processInstruction(const Yarn::Instruction::StoreVariableInstruction& instruction)
{
    assert(instruction.variableName.has_value());
    variableStorage[instruction.variableName.value()] = variableStack.top();
}

void YarnVM::processInstruction(const Yarn::Instruction::StopInstruction& instruction)
{
    runningState = STOPPED;
    if (callbacks) callbacks->onProgramStopped();
}

void YarnVM::processInstruction(const Yarn::Instruction::RunNodeInstruction& instruction)
{
    assert(instruction.nodeName.has_value());

    returnStack = ReturnStack();    // per Yarn documentation, a hard jump to a new node clears the return stack from prior detours

    loadNode(instruction.nodeName.value());
}

void YarnVM::processInstruction(const Yarn::Instruction::PeekAndRunNodeInstruction& instruction)
{
    assert(!variableStack.empty() && has_string_value(variableStack.top()));

    const std::string& runNode = get_string_value(variableStack.top());

    returnStack = ReturnStack();    // per Yarn documentation, a hard jump to a new node clears the return stack from prior detours

    loadNode(runNode);

    variableStack.pop();
}

void YarnVM::processInstruction(const Yarn::Instruction::ReturnInstruction& instruction)
{
    if (this->returnStack.size())
    {
        const ReturnLocation rloc = returnStack.top();
        returnStack.pop();

        this->loadNode(rloc.first, rloc.second);
        this->advance(); // -- advance from the jump point

    }
    else
    {
        runningState = STOPPED;
        if (callbacks) callbacks->onProgramStopped();
    }
}

void YarnVM::processInstruction(const Yarn::Instruction::DetourToNodeInstruction& instruction)
{
    assert(instruction.nodeName.has_value());
    assert(currentNode && currentNode->name.has_value());

    const std::string& detourNode = instruction.nodeName.value();

    ReturnLocation rloc = {currentNode->name.value(), instructionPointer};

    returnStack.push(rloc);

    loadNode(instruction.nodeName.value());
}

void YarnVM::processInstruction(const Yarn::Instruction::PeekAndDetourToNode& instruction)
{
    assert(!variableStack.empty() && has_string_value(variableStack.top()));

    const std::string& detourNode = get_string_value(variableStack.top());

    ReturnLocation rloc = { currentNode->name.value(), instructionPointer };

    returnStack.push(rloc);

    loadNode(detourNode);

    variableStack.pop();
}

void YarnVM::processInstruction(const Yarn::Instruction::AddSaliencyCandidateInstruction& instruction)
{
    assert(0 && "NYI");
    ///\todo is the incoming instruction containing the saliency value of the line group?
}

void YarnVM::processInstruction(const Yarn::Instruction::AddSaliencyCandidateFromNodeInstruction& instruction)
{
    assert(0 && "NYI");
    ///\todo does the compiler evaluate the node saliency values and give them to us?
}

void YarnVM::processInstruction(const Yarn::Instruction::SelectSaliencyCandidateInstruction& instruction)
{
    assert(0 && "NYI");
    ///\todo this will determine which version of saliency is relevant and choose a winner with an eval function, then jump to the specified instruction
}

