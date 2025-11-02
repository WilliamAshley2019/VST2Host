// ==============================================================================
// FILE: VST1Bridge32.cpp (32-bit executable that loads VST1 plugins)
// COMPILE THIS AS 32-BIT!
// ==============================================================================
#include <JuceHeader.h>
#include "BridgeProtocol.h"
#include <windows.h>

// VST 1.0 structures (simplified - adapt based on your VST SDK)
struct AEffect
{
    int32_t magic;
    void* dispatcher;
    void* process;
    void* setParameter;
    void* getParameter;

    int32_t numPrograms;
    int32_t numParams;
    int32_t numInputs;
    int32_t numOutputs;

    int32_t flags;
    void* resvd1;
    void* resvd2;
    int32_t initialDelay;

    int32_t realQualities;
    int32_t offQualities;
    float ioRatio;

    void* object;
    void* user;
    int32_t uniqueID;
    int32_t version;

    void* processReplacing;
    char future[60];
};

typedef AEffect* (*VSTPluginMain)(void* (*audioMaster)(AEffect*, int32_t, int32_t, int32_t, void*, float));
typedef intptr_t(*DispatcherProc)(AEffect*, int32_t, int32_t, intptr_t, void*, float);
typedef void (*ProcessReplacingProc)(AEffect*, float**, float**, int32_t);
typedef void (*SetParameterProc)(AEffect*, int32_t, float);
typedef float (*GetParameterProc)(AEffect*, int32_t);

// VST opcodes
enum
{
    effOpen = 0,
    effClose = 1,
    effSetProgram = 2,
    effGetProgram = 3,
    effSetSampleRate = 10,
    effSetBlockSize = 11,
    effMainsChanged = 12,
    effEditGetRect = 13,
    effEditOpen = 14,
    effEditClose = 15
};

// Audio Master opcodes
enum
{
    audioMasterVersion = 1,
    audioMasterCurrentId = 2,
    audioMasterIdle = 3,
    audioMasterGetSampleRate = 4,
    audioMasterGetBlockSize = 5,
    audioMasterGetCurrentProcessLevel = 6,
    audioMasterGetAutomationState = 7
};

class VST1Bridge32
{
public:
    VST1Bridge32(const juce::String& pipeNameTo, const juce::String& pipeNameFrom)
    {
        pipeToHost = std::make_unique<juce::NamedPipe>();
        pipeFromHost = std::make_unique<juce::NamedPipe>();

        if (!pipeToHost->openExisting(pipeNameFrom) ||
            !pipeFromHost->openExisting(pipeNameTo))
        {
            DBG("Failed to open pipes");
            return;
        }

        DBG("Bridge32 connected to pipes");
        isConnected = true;
    }

    ~VST1Bridge32()
    {
        unloadPlugin();
    }

    void run()
    {
        while (isConnected && !shouldQuit)
        {
            VST1Bridge::MessageHeader header;
            if (!receiveMessage(header))
            {
                DBG("Failed to receive message header");
                break;
            }

            handleMessage(header);
        }
    }

private:
    std::unique_ptr<juce::NamedPipe> pipeToHost;
    std::unique_ptr<juce::NamedPipe> pipeFromHost;

    HMODULE dllHandle = nullptr;
    AEffect* effect = nullptr;

    bool isConnected = false;
    bool shouldQuit = false;

    double sampleRate = 44100.0;
    int blockSize = 512;

    juce::HeapBlock<float*> inputBuffers;
    juce::HeapBlock<float*> outputBuffers;
    juce::HeapBlock<float> audioBuffer;

    bool receiveMessage(VST1Bridge::MessageHeader& header)
    {
        if (!pipeFromHost || !pipeFromHost->isOpen())
            return false;

        return pipeFromHost->read(&header, sizeof(header), 5000) == sizeof(header);
    }

    bool sendResponse(const VST1Bridge::ResponseMessage& response)
    {
        if (!pipeToHost || !pipeToHost->isOpen())
            return false;

        VST1Bridge::MessageHeader header;
        header.type = VST1Bridge::MessageType::Response;
        header.dataSize = sizeof(response);
        header.sequenceId = 0;

        if (pipeToHost->write(&header, sizeof(header), 1000) != sizeof(header))
            return false;

        return pipeToHost->write(&response, sizeof(response), 1000) == sizeof(response);
    }

    void handleMessage(const VST1Bridge::MessageHeader& header)
    {
        VST1Bridge::ResponseMessage response;
        response.success = false;
        response.errorMessage[0] = '\0';

        switch (header.type)
        {
        case VST1Bridge::MessageType::LoadPlugin:
            handleLoadPlugin(header, response);
            break;

        case VST1Bridge::MessageType::UnloadPlugin:
            handleUnloadPlugin(response);
            break;

        case VST1Bridge::MessageType::SetSampleRate:
            handleSetSampleRate(header, response);
            break;

        case VST1Bridge::MessageType::SetBlockSize:
            handleSetBlockSize(header, response);
            break;

        case VST1Bridge::MessageType::ProcessAudio:
            handleProcessAudio(header, response);
            break;

        case VST1Bridge::MessageType::Suspend:
            handleSuspend(response);
            break;

        case VST1Bridge::MessageType::Resume:
            handleResume(response);
            break;

        case VST1Bridge::MessageType::Shutdown:
            response.success = true;
            sendResponse(response);
            shouldQuit = true;
            return;

        default:
            strcpy_s(response.errorMessage, "Unknown message type");
            break;
        }

        sendResponse(response);
    }

    void handleLoadPlugin(const VST1Bridge::MessageHeader& header, VST1Bridge::ResponseMessage& response)
    {
        VST1Bridge::LoadPluginMessage msg;
        if (pipeFromHost->read(&msg, sizeof(msg), 2000) != sizeof(msg))
        {
            strcpy_s(response.errorMessage, "Failed to read load message");
            return;
        }

        unloadPlugin();

        dllHandle = LoadLibraryA(msg.dllPath);
        if (!dllHandle)
        {
            strcpy_s(response.errorMessage, "Failed to load DLL");
            return;
        }

        // Try different entry point names
        auto mainProc = (VSTPluginMain)GetProcAddress(dllHandle, "VSTPluginMain");
        if (!mainProc)
            mainProc = (VSTPluginMain)GetProcAddress(dllHandle, "main");
        if (!mainProc)
            mainProc = (VSTPluginMain)GetProcAddress(dllHandle, "MAIN");

        if (!mainProc)
        {
            strcpy_s(response.errorMessage, "No valid entry point found");
            FreeLibrary(dllHandle);
            dllHandle = nullptr;
            return;
        }

        effect = mainProc(audioMasterCallback);
        if (!effect)
        {
            strcpy_s(response.errorMessage, "Plugin failed to instantiate");
            FreeLibrary(dllHandle);
            dllHandle = nullptr;
            return;
        }

        // Check magic number
        if (effect->magic != 0x56737450) // 'VstP'
        {
            strcpy_s(response.errorMessage, "Invalid VST magic number");
            FreeLibrary(dllHandle);
            dllHandle = nullptr;
            effect = nullptr;
            return;
        }

        // Initialize
        dispatcher(effOpen, 0, 0, nullptr, 0.0f);

        response.success = true;
        DBG("Plugin loaded successfully");
    }

    void handleUnloadPlugin(VST1Bridge::ResponseMessage& response)
    {
        unloadPlugin();
        response.success = true;
    }

    void handleSetSampleRate(const VST1Bridge::MessageHeader& header, VST1Bridge::ResponseMessage& response)
    {
        VST1Bridge::SetSampleRateMessage msg;
        if (pipeFromHost->read(&msg, sizeof(msg), 2000) != sizeof(msg))
            return;

        sampleRate = msg.sampleRate;

        if (effect)
            dispatcher(effSetSampleRate, 0, 0, nullptr, (float)sampleRate);

        response.success = true;
    }

    void handleSetBlockSize(const VST1Bridge::MessageHeader& header, VST1Bridge::ResponseMessage& response)
    {
        VST1Bridge::SetBlockSizeMessage msg;
        if (pipeFromHost->read(&msg, sizeof(msg), 2000) != sizeof(msg))
            return;

        blockSize = msg.blockSize;

        if (effect)
        {
            dispatcher(effSetBlockSize, 0, blockSize, nullptr, 0.0f);

            // Allocate audio buffers
            int maxChannels = juce::jmax(effect->numInputs, effect->numOutputs);
            inputBuffers.allocate(maxChannels, true);
            outputBuffers.allocate(maxChannels, true);
            audioBuffer.allocate(maxChannels * blockSize, true);

            for (int i = 0; i < maxChannels; ++i)
            {
                inputBuffers[i] = audioBuffer.get() + (i * blockSize);
                outputBuffers[i] = audioBuffer.get() + (i * blockSize);
            }
        }

        response.success = true;
    }

    void handleProcessAudio(const VST1Bridge::MessageHeader& header, VST1Bridge::ResponseMessage& response)
    {
        VST1Bridge::ProcessAudioMessage msg;
        if (pipeFromHost->read(&msg, sizeof(msg), 2000) != sizeof(msg))
            return;

        if (!effect || !effect->processReplacing)
        {
            strcpy_s(response.errorMessage, "No plugin loaded or processReplacing not available");
            return;
        }

        // Read interleaved audio data
        int audioDataSize = msg.numSamples * msg.numInputs * sizeof(float);
        juce::HeapBlock<float> interleavedInput;
        interleavedInput.allocate(msg.numSamples * msg.numInputs, true);

        if (pipeFromHost->read(interleavedInput.get(), audioDataSize, 2000) != audioDataSize)
        {
            strcpy_s(response.errorMessage, "Failed to read audio data");
            return;
        }

        // Deinterleave to plugin buffers
        for (int ch = 0; ch < msg.numInputs; ++ch)
        {
            for (int i = 0; i < msg.numSamples; ++i)
                inputBuffers[ch][i] = interleavedInput[i * msg.numInputs + ch];
        }

        // Process
        auto processFunc = (ProcessReplacingProc)effect->processReplacing;
        processFunc(effect, inputBuffers.get(), outputBuffers.get(), msg.numSamples);

        response.success = true;
        sendResponse(response);

        // Interleave and send back
        juce::HeapBlock<float> interleavedOutput;
        interleavedOutput.allocate(msg.numSamples * msg.numOutputs, true);

        for (int ch = 0; ch < msg.numOutputs; ++ch)
        {
            for (int i = 0; i < msg.numSamples; ++i)
                interleavedOutput[i * msg.numOutputs + ch] = outputBuffers[ch][i];
        }

        pipeToHost->write(interleavedOutput.get(), msg.numSamples * msg.numOutputs * sizeof(float), 2000);
    }

    void handleSuspend(VST1Bridge::ResponseMessage& response)
    {
        if (effect)
            dispatcher(effMainsChanged, 0, 0, nullptr, 0.0f);
        response.success = true;
    }

    void handleResume(VST1Bridge::ResponseMessage& response)
    {
        if (effect)
            dispatcher(effMainsChanged, 0, 1, nullptr, 0.0f);
        response.success = true;
    }

    void unloadPlugin()
    {
        if (effect)
        {
            dispatcher(effClose, 0, 0, nullptr, 0.0f);
            effect = nullptr;
        }

        if (dllHandle)
        {
            FreeLibrary(dllHandle);
            dllHandle = nullptr;
        }
    }

    intptr_t dispatcher(int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt)
    {
        if (effect && effect->dispatcher)
        {
            auto dispatchFunc = (DispatcherProc)effect->dispatcher;
            return dispatchFunc(effect, opcode, index, value, ptr, opt);
        }
        return 0;
    }

    static intptr_t VSTCALLBACK audioMasterCallback(AEffect* effect, int32_t opcode,
        int32_t index, intptr_t value,
        void* ptr, float opt)
    {
        // Minimal host implementation
        switch (opcode)
        {
        case audioMasterVersion:
            return 2400; // VST 2.4

        case audioMasterCurrentId:
            return 0;

        case audioMasterGetSampleRate:
            return 44100;

        case audioMasterGetBlockSize:
            return 512;

        default:
            return 0;
        }
    }
};

// Main entry point for 32-bit bridge
int main(int argc, char* argv[])
{
    if (argc < 3)
    {
        DBG("Usage: VST1Bridge32.exe <pipeNameTo> <pipeNameFrom>");
        return 1;
    }

    juce::String pipeNameTo = argv[1];
    juce::String pipeNameFrom = argv[2];

    DBG("VST1Bridge32 starting with pipes: " + pipeNameTo + " / " + pipeNameFrom);

    VST1Bridge32 bridge(pipeNameTo, pipeNameFrom);
    bridge.run();

    return 0;
}