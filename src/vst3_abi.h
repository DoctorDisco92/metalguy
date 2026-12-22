/* The VST3 ABI, hand-written from the published interface definitions. No Steinberg SDK in this repository.
 * Derived from wrapper/vst3_abi.h of mpc-vst-plugins (MIT, (c) 2026 sd88me), cut down to what an effect without an editor needs.
 * On Windows (and with -DMD_VST3_COM, which the Linux test build uses) it follows the COM layout the SDK uses there: the first
 * three IID fields are little-endian and tresult uses the COM error codes. Every interface starts with FUnknown's three slots;
 * an object's first member is its vtable pointer. */
#pragma once
typedef __INT32_TYPE__ int32_t; typedef __INT64_TYPE__ int64_t; typedef __UINT64_TYPE__ uint64_t;
typedef __UINT32_TYPE__ uint32_t; typedef __UINT16_TYPE__ uint16_t; typedef __UINT8_TYPE__ uint8_t; typedef __INT16_TYPE__ int16_t;

typedef int32_t tresult;
typedef uint8_t TUID[16];
typedef uint16_t char16;
typedef char16 String128[128];
#if defined(_WIN32) || defined(MD_VST3_COM)
enum { kNoInterface = (int)0x80004002, kResultOk = 0, kResultFalse = 1, kInvalidArgument = (int)0x80070057, kNotImplemented = (int)0x80004001, kInternalError = (int)0x80004005 };
#define IID(a, b, c, d) { (a) & 255, ((a) >> 8) & 255, ((a) >> 16) & 255, (a) >> 24, ((b) >> 16) & 255, (b) >> 24, (b) & 255, ((b) >> 8) & 255, \
                          (c) >> 24, ((c) >> 16) & 255, ((c) >> 8) & 255, (c) & 255, (d) >> 24, ((d) >> 16) & 255, ((d) >> 8) & 255, (d) & 255 }
#else
enum { kNoInterface = -1, kResultOk = 0, kResultFalse = 1, kInvalidArgument = 2, kNotImplemented = 3, kInternalError = 4 };
#define IID(a, b, c, d) { (a) >> 24, ((a) >> 16) & 255, ((a) >> 8) & 255, (a) & 255, (b) >> 24, ((b) >> 16) & 255, ((b) >> 8) & 255, (b) & 255, \
                          (c) >> 24, ((c) >> 16) & 255, ((c) >> 8) & 255, (c) & 255, (d) >> 24, ((d) >> 16) & 255, ((d) >> 8) & 255, (d) & 255 }
#endif
static const TUID iid_FUnknown = IID(0x00000000u, 0x00000000u, 0xC0000000u, 0x00000046u);
static const TUID iid_IPluginBase = IID(0x22888DDBu, 0x156E45AEu, 0x8358B348u, 0x08190625u);
static const TUID iid_IPluginFactory = IID(0x7A4D811Cu, 0x52114A1Fu, 0xAED9D2EEu, 0x0B43BF9Fu);
static const TUID iid_IPluginFactory2 = IID(0x0007B650u, 0xF24B4C0Bu, 0xA464EDB9u, 0xF00B2ABBu);
static const TUID iid_IComponent = IID(0xE831FF31u, 0xF2D54301u, 0x928EBBEEu, 0x25697802u);
static const TUID iid_IAudioProcessor = IID(0x42043F99u, 0xB7DA453Cu, 0xA569E79Du, 0x9AAEC33Du);
static const TUID iid_IEditController = IID(0xDCD7BBE3u, 0x7742448Du, 0xA874AACCu, 0x979C759Eu);
static const TUID iid_IMidiMapping = IID(0xDF0FF9F7u, 0x49B74669u, 0xB63AB732u, 0x7ADBF5E5u);
static const TUID iid_IProcessContextRequirements = IID(0x2A654303u, 0xEF764E3Du, 0x95B5FE83u, 0x730EF6D0u);

#define FUNKNOWN_SLOTS(T) \
    tresult (*queryInterface)(void *self, const TUID iid, void **obj); \
    uint32_t (*addRef)(void *self); \
    uint32_t (*release)(void *self);
typedef struct { FUNKNOWN_SLOTS(void) } FUnknownVtbl;
typedef struct { const FUnknownVtbl *v; } FUnknown;

typedef struct { char vendor[64], url[256], email[128]; int32_t flags; } PFactoryInfo;
typedef struct { TUID cid; int32_t cardinality; char category[32], name[64]; } PClassInfo;
typedef struct {
    TUID cid; int32_t cardinality; char category[32], name[64];
    uint32_t classFlags; char subCategories[128], vendor[64], version[64], sdkVersion[64];
} PClassInfo2;
typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*getFactoryInfo)(void *self, PFactoryInfo *info);
    int32_t (*countClasses)(void *self);
    tresult (*getClassInfo)(void *self, int32_t index, PClassInfo *info);
    tresult (*createInstance)(void *self, const char *cid, const char *iid, void **obj);
    tresult (*getClassInfo2)(void *self, int32_t index, PClassInfo2 *info);
} FactoryVtbl;

typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*read)(void *self, void *buffer, int32_t n, int32_t *done);
    tresult (*write)(void *self, void *buffer, int32_t n, int32_t *done);
    tresult (*seek)(void *self, int64_t pos, int32_t mode, int64_t *result);
    tresult (*tell)(void *self, int64_t *pos);
} IBStreamVtbl;
typedef struct { const IBStreamVtbl *v; } IBStream;

typedef struct { int32_t mediaType, direction, channelCount; String128 name; int32_t busType; uint32_t flags; } BusInfo;
typedef struct { int32_t mediaType, busIndex, channel; } RoutingInfo;
enum { kAudio = 0, kEvent = 1, kInput = 0, kOutput = 1, kMain = 0, kDefaultActive = 1 };

typedef struct { int32_t processMode, symbolicSampleSize, maxSamplesPerBlock; double sampleRate; } ProcessSetup;
typedef struct { int32_t numChannels; uint64_t silenceFlags; float **channelBuffers32; } AudioBusBuffers;
typedef struct {
    uint32_t state; double sampleRate; int64_t projectTimeSamples, systemTime, continousTimeSamples;
    double projectTimeMusic, barPositionMusic, cycleStartMusic, cycleEndMusic, tempo;
    int32_t timeSigNumerator, timeSigDenominator;
    struct { uint8_t keyNote, rootNote; int16_t chordMask; } chord;
    int32_t smpteOffsetSubframes;
    struct { uint32_t framesPerSecond, flags; } frameRate;
    int32_t samplesToNextClock;
} ProcessContext;
enum { kPlaying = 1 << 1, kProjectTimeMusicValid = 1 << 9, kTempoValid = 1 << 10 };

typedef struct {
    FUNKNOWN_SLOTS(void)
    uint32_t (*getParameterId)(void *self);
    int32_t (*getPointCount)(void *self);
    tresult (*getPoint)(void *self, int32_t index, int32_t *offset, double *value);
    tresult (*addPoint)(void *self, int32_t offset, double value, int32_t *index);
} IParamValueQueueVtbl;
typedef struct { const IParamValueQueueVtbl *v; } IParamValueQueue;
typedef struct {
    FUNKNOWN_SLOTS(void)
    int32_t (*getParameterCount)(void *self);
    IParamValueQueue *(*getParameterData)(void *self, int32_t index);
    IParamValueQueue *(*addParameterData)(void *self, const uint32_t *id, int32_t *index);
} IParameterChangesVtbl;
typedef struct { const IParameterChangesVtbl *v; } IParameterChanges;

typedef struct {
    int32_t busIndex, sampleOffset; double ppqPosition; uint16_t flags, type;
    union {
        struct { int16_t channel, pitch; float tuning, velocity; int32_t length, noteId; } noteOn;
        struct { int16_t channel, pitch; float velocity; int32_t noteId; float tuning; } noteOff;
        struct { uint32_t size, type; const uint8_t *bytes; } data;
        struct { int16_t channel, pitch; float pressure; int32_t noteId; } polyPressure;
        struct { uint32_t typeId; int32_t noteId; uint32_t textLen; const char16 *text; } noteExpressionText;
    };
} Event;
enum { kNoteOnEvent = 0, kNoteOffEvent = 1, kPolyPressureEvent = 3 };
typedef struct {
    FUNKNOWN_SLOTS(void)
    int32_t (*getEventCount)(void *self);
    tresult (*getEvent)(void *self, int32_t index, Event *e);
    tresult (*addEvent)(void *self, Event *e);
} IEventListVtbl;
typedef struct { const IEventListVtbl *v; } IEventList;

typedef struct {
    int32_t processMode, symbolicSampleSize, numSamples, numInputs, numOutputs;
    AudioBusBuffers *inputs, *outputs;
    IParameterChanges *inputParameterChanges, *outputParameterChanges;
    IEventList *inputEvents, *outputEvents;
    ProcessContext *processContext;
} ProcessData;

typedef struct {
    uint32_t id; String128 title, shortTitle, units; int32_t stepCount; double defaultNormalizedValue;
    int32_t unitId, flags;
} ParameterInfo;
enum { kCanAutomate = 1, kIsReadOnly = 2, kIsList = 8, kIsHidden = 16, kIsProgramChange = 1 << 15, kIsBypass = 1 << 16 };

typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*beginEdit)(void *self, uint32_t id);
    tresult (*performEdit)(void *self, uint32_t id, double value);
    tresult (*endEdit)(void *self, uint32_t id);
    tresult (*restartComponent)(void *self, int32_t flags);
} IComponentHandlerVtbl;
typedef struct { const IComponentHandlerVtbl *v; } IComponentHandler;

typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*initialize)(void *self, FUnknown *context);
    tresult (*terminate)(void *self);
    tresult (*getControllerClassId)(void *self, TUID cid);
    tresult (*setIoMode)(void *self, int32_t mode);
    int32_t (*getBusCount)(void *self, int32_t type, int32_t dir);
    tresult (*getBusInfo)(void *self, int32_t type, int32_t dir, int32_t index, BusInfo *bus);
    tresult (*getRoutingInfo)(void *self, RoutingInfo *in, RoutingInfo *out);
    tresult (*activateBus)(void *self, int32_t type, int32_t dir, int32_t index, uint8_t state);
    tresult (*setActive)(void *self, uint8_t state);
    tresult (*setState)(void *self, IBStream *state);
    tresult (*getState)(void *self, IBStream *state);
} ComponentVtbl;
typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*setBusArrangements)(void *self, uint64_t *inputs, int32_t numIns, uint64_t *outputs, int32_t numOuts);
    tresult (*getBusArrangement)(void *self, int32_t dir, int32_t index, uint64_t *arr);
    tresult (*canProcessSampleSize)(void *self, int32_t size);
    uint32_t (*getLatencySamples)(void *self);
    tresult (*setupProcessing)(void *self, ProcessSetup *setup);
    tresult (*setProcessing)(void *self, uint8_t state);
    tresult (*process)(void *self, ProcessData *data);
    uint32_t (*getTailSamples)(void *self);
} ProcessorVtbl;
typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*initialize)(void *self, FUnknown *context);
    tresult (*terminate)(void *self);
    tresult (*setComponentState)(void *self, IBStream *state);
    tresult (*setState)(void *self, IBStream *state);
    tresult (*getState)(void *self, IBStream *state);
    int32_t (*getParameterCount)(void *self);
    tresult (*getParameterInfo)(void *self, int32_t index, ParameterInfo *info);
    tresult (*getParamStringByValue)(void *self, uint32_t id, double value, char16 *string);
    tresult (*getParamValueByString)(void *self, uint32_t id, char16 *string, double *value);
    double (*normalizedParamToPlain)(void *self, uint32_t id, double value);
    double (*plainParamToNormalized)(void *self, uint32_t id, double value);
    double (*getParamNormalized)(void *self, uint32_t id);
    tresult (*setParamNormalized)(void *self, uint32_t id, double value);
    tresult (*setComponentHandler)(void *self, IComponentHandler *handler);
    void *(*createView)(void *self, const char *name);
} ControllerVtbl;
typedef struct {
    FUNKNOWN_SLOTS(void)
    tresult (*getMidiControllerAssignment)(void *self, int32_t bus, int16_t channel, int16_t ctrl, uint32_t *id);
} MidiMappingVtbl;
typedef struct {
    FUNKNOWN_SLOTS(void)
    uint32_t (*getProcessContextRequirements)(void *self);
} CtxReqVtbl;


enum { kNeedTempo = 1 << 6, kParamValuesChanged = 1 << 2, kStereo = 3 };
/* Sizes and offsets on 64-bit targets (LP64 and LLP64 agree), checked against the SDK's headers: a typo above fails the build. */
#include <stddef.h>
static_assert(sizeof(PClassInfo2) == 440 && offsetof(PClassInfo2, sdkVersion) == 376, "PClassInfo2");
static_assert(sizeof(BusInfo) == 276 && offsetof(BusInfo, busType) == 268, "BusInfo");
static_assert(sizeof(ProcessContext) == 112 && offsetof(ProcessContext, tempo) == 72, "ProcessContext");
static_assert(sizeof(ProcessData) == 80 && offsetof(ProcessData, processContext) == 72, "ProcessData");
static_assert(sizeof(ParameterInfo) == 792 && offsetof(ParameterInfo, flags) == 788, "ParameterInfo");
static_assert(sizeof(AudioBusBuffers) == 24 && sizeof(PFactoryInfo) == 452 && sizeof(PClassInfo) == 116, "small structs");
