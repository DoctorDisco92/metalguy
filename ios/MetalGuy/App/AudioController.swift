import AVFoundation
import Foundation

/// Guitar in -> MetalGuy (an audio unit running our engine) -> output, with an AVAudioEngine.
final class AudioController: NSObject, ObservableObject {
    @Published private(set) var running = false
    @Published private(set) var status = "Audio off"
    private let engine = AVAudioEngine()
    private let inMix = AVAudioMixerNode()          // turns a mono input (iPad microphone, one-channel interface) into stereo
    private var unit: AVAudioUnit?
    private let rig: Rig
    private var started = false

    init(rig: Rig) {
        self.rig = rig
        super.init()
        let desc = AudioComponentDescription(componentType: kAudioUnitType_Effect,
                                             componentSubType: 0x4D67_4464,           // 'MgDd'
                                             componentManufacturer: 0x4472_4473,      // 'DrDs'
                                             componentFlags: 0, componentFlagsMask: 0)
        AUAudioUnit.registerSubclass(MGAudioUnit.self, as: desc, name: "Doctor Disco: MetalGuy", version: 2200)
        AVAudioUnit.instantiate(with: desc, options: []) { [weak self] u, err in
            DispatchQueue.main.async {
                guard let self = self, let u = u, let au = u.auAudioUnit as? MGAudioUnit else {
                    self?.status = "Could not create the audio unit: \(err?.localizedDescription ?? "unknown")"; return
                }
                self.unit = u
                self.rig.attach(au.engine)
            }
        }
        let nc = NotificationCenter.default
        nc.addObserver(self, selector: #selector(configChanged), name: .AVAudioEngineConfigurationChange, object: engine)
        nc.addObserver(self, selector: #selector(interruption(_:)), name: AVAudioSession.interruptionNotification, object: nil)
        nc.addObserver(self, selector: #selector(routeChanged), name: AVAudioSession.routeChangeNotification, object: nil)
    }

    func toggle() { running ? stop() : start() }

    func start() {
        let session = AVAudioSession.sharedInstance()
        session.requestRecordPermission { [weak self] ok in
            DispatchQueue.main.async {
                guard let self = self else { return }
                guard ok else { self.status = "Microphone access is off: allow it in Settings > MetalGuy"; return }
                self.begin()
            }
        }
    }

    private func begin() {
        guard let unit = unit else { status = "Audio unit not ready"; return }
        let session = AVAudioSession.sharedInstance()
        do {
            // .measurement switches off the system's voice processing (gain control, noise reduction), which a guitar signal must not go through
            try session.setCategory(.playAndRecord, mode: .measurement, options: [.defaultToSpeaker, .allowBluetoothA2DP])
            try session.setPreferredIOBufferDuration(0.005)
            try session.setActive(true)
            if engine.isRunning { engine.stop() }
            let input = engine.inputNode
            let inFmt = input.outputFormat(forBus: 0)
            guard inFmt.sampleRate > 0, inFmt.channelCount > 0 else { status = "No audio input found"; return }
            let stereo = AVAudioFormat(standardFormatWithSampleRate: inFmt.sampleRate, channels: 2)!
            if unit.engine == nil { engine.attach(unit); engine.attach(inMix) }
            engine.connect(input, to: inMix, format: inFmt)
            engine.connect(inMix, to: unit, format: stereo)
            engine.connect(unit, to: engine.mainMixerNode, format: stereo)
            engine.prepare()
            try engine.start()
            started = true; running = true
            describeRoute()
        } catch {
            status = "Audio error: \(error.localizedDescription)"
            running = false
        }
    }

    func stop() {
        engine.stop(); running = false; status = "Audio off"
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
    }

    private func describeRoute() {
        let r = AVAudioSession.sharedInstance().currentRoute
        let inName = r.inputs.first?.portName ?? "no input", outName = r.outputs.first?.portName ?? "no output"
        let speaker = r.outputs.contains { $0.portType == .builtInSpeaker }
        let ms = AVAudioSession.sharedInstance().ioBufferDuration * 1000
        status = "\(inName) > \(outName)  \(String(format: "%.1f", ms)) ms" + (speaker ? "  (use headphones: the speaker feeds back into the microphone)" : "")
    }

    @objc private func routeChanged() { DispatchQueue.main.async { if self.running { self.describeRoute() } } }

    @objc private func configChanged() {
        DispatchQueue.main.async { if self.started && self.running { self.begin() } }     // the device changed its sample rate or channels: rebuild
    }

    @objc private func interruption(_ n: Notification) {
        guard let v = n.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt, let t = AVAudioSession.InterruptionType(rawValue: v) else { return }
        DispatchQueue.main.async {
            if t == .began { self.running = false; self.status = "Interrupted" }
            else if self.started { self.begin() }
        }
    }
}
