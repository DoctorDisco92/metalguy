import SwiftUI

@main
struct MetalGuyApp: App {
    @StateObject private var rig: Rig
    @StateObject private var audio: AudioController

    init() {
        let r = Rig()
        _rig = StateObject(wrappedValue: r)
        _audio = StateObject(wrappedValue: AudioController(rig: r))
    }

    var body: some Scene {
        WindowGroup { ContentView(rig: rig, audio: audio) }
    }
}
