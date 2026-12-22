// MetalGuy as an Audio Unit (AUv3 class) living inside the app: the app registers it and puts it between the input and the output
// of an AVAudioEngine. The same class can later be shipped in an app extension to appear in GarageBand, AUM and other hosts.
// SPDX-License-Identifier: MIT
#import <AudioToolbox/AudioToolbox.h>
#import <AVFoundation/AVFoundation.h>
#import "mg_engine.h"

NS_ASSUME_NONNULL_BEGIN
@interface MGAudioUnit : AUAudioUnit
@property (nonatomic, readonly) MGEngine* engine;
@end
NS_ASSUME_NONNULL_END
