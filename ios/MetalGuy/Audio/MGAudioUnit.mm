// SPDX-License-Identifier: MIT
#import "MGAudioUnit.h"

@implementation MGAudioUnit
{
    AUAudioUnitBus* _inBus;
    AUAudioUnitBus* _outBus;
    AUAudioUnitBusArray* _inBusses;
    AUAudioUnitBusArray* _outBusses;
    AVAudioPCMBuffer* _inBuf;       // where the input is pulled into
    AVAudioPCMBuffer* _outBuf;      // used when the host gives no memory for the output
    MGEngine* _engine;
}

- (MGEngine*)engine { return _engine; }

- (instancetype)initWithComponentDescription:(AudioComponentDescription)desc options:(AudioComponentInstantiationOptions)options error:(NSError**)outError
{
    self = [super initWithComponentDescription:desc options:options error:outError];
    if (!self) return nil;
    AVAudioFormat* fmt = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000.0 channels:2];
    _inBus = [[AUAudioUnitBus alloc] initWithFormat:fmt error:outError];
    _outBus = [[AUAudioUnitBus alloc] initWithFormat:fmt error:outError];
    if (!_inBus || !_outBus) return nil;
    _inBusses = [[AUAudioUnitBusArray alloc] initWithAudioUnit:self busType:AUAudioUnitBusTypeInput busses:@[_inBus]];
    _outBusses = [[AUAudioUnitBusArray alloc] initWithAudioUnit:self busType:AUAudioUnitBusTypeOutput busses:@[_outBus]];
    self.maximumFramesToRender = 4096;
    _engine = mg_create(48000.f);
    return self;
}

- (void)dealloc { if (_engine) mg_destroy(_engine); }

- (AUAudioUnitBusArray*)inputBusses { return _inBusses; }
- (AUAudioUnitBusArray*)outputBusses { return _outBusses; }

- (BOOL)allocateRenderResourcesAndReturnError:(NSError**)outError
{
    if (![super allocateRenderResourcesAndReturnError:outError]) return NO;
    AVAudioFormat* inF = _inBus.format; AVAudioFormat* outF = _outBus.format;
    if (inF.channelCount != 2 || outF.channelCount != 2 || inF.interleaved || outF.interleaved)
    {
        if (outError) *outError = [NSError errorWithDomain:NSOSStatusErrorDomain code:kAudioUnitErr_FormatNotSupported userInfo:nil];
        return NO;
    }
    const AVAudioFrameCount maxN = self.maximumFramesToRender;
    _inBuf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:inF frameCapacity:maxN];
    _outBuf = [[AVAudioPCMBuffer alloc] initWithPCMFormat:outF frameCapacity:maxN];
    mg_prepare(_engine, (float)outF.sampleRate);
    return YES;
}

- (void)deallocateRenderResources
{
    _inBuf = nil; _outBuf = nil;
    [super deallocateRenderResources];
}

- (AUInternalRenderBlock)internalRenderBlock
{
    MGEngine* eng = _engine;
    // The block keeps the buffers it needs; they are created in allocateRenderResources, before the first render call.
    __unsafe_unretained MGAudioUnit* me = self;
    return ^AUAudioUnitStatus(AudioUnitRenderActionFlags* flags, const AudioTimeStamp* ts, AUAudioFrameCount frames, NSInteger outputBusNumber,
                              AudioBufferList* outABL, const AURenderEvent* events, AURenderPullInputBlock pull)
    {
        AVAudioPCMBuffer* ib = me->_inBuf; AVAudioPCMBuffer* ob = me->_outBuf;
        if (!ib || !ob || !pull || frames > ib.frameCapacity) return kAudioUnitErr_TooManyFramesToProcess;
        AudioBufferList* inABL = ib.mutableAudioBufferList;
        for (UInt32 i = 0; i < inABL->mNumberBuffers; ++i) inABL->mBuffers[i].mDataByteSize = frames * sizeof(float);   // the host may have shrunk them
        AudioUnitRenderActionFlags pf = 0;
        const OSStatus st = pull(&pf, ts, frames, 0, inABL);
        if (st != noErr) return st;
        const float* inL = (const float*)inABL->mBuffers[0].mData;
        const float* inR = inABL->mNumberBuffers > 1 ? (const float*)inABL->mBuffers[1].mData : inL;

        AudioBufferList* tmp = ob.mutableAudioBufferList;
        float* outL = (float*)outABL->mBuffers[0].mData; float* outR = outABL->mNumberBuffers > 1 ? (float*)outABL->mBuffers[1].mData : NULL;
        const bool own = !outL || !outR;
        if (own) { outL = (float*)tmp->mBuffers[0].mData; outR = (float*)tmp->mBuffers[1].mData; }
        mg_process(eng, inL, inR, outL, outR, (int)frames);
        for (UInt32 i = 0; i < outABL->mNumberBuffers; ++i)
        {
            outABL->mBuffers[i].mDataByteSize = frames * sizeof(float);
            if (own) outABL->mBuffers[i].mData = i == 0 ? outL : outR;
        }
        return noErr;
    };
}

@end
