import SwiftUI

struct ContentView: View {
    @ObservedObject var rig: Rig
    @ObservedObject var audio: AudioController
    @State private var tab = 0
    private let tick = Timer.publish(every: 0.05, on: .main, in: .common).autoconnect()
    @Environment(\.scenePhase) private var phase

    var body: some View {
        VStack(spacing: 0) {
            bar
            GeometryReader { geo in
                let s = min(geo.size.width / rig.layout.width, geo.size.height / rig.layout.height)
                if rig.layout.tabs.indices.contains(tab) {
                    SkinPage(rig: rig, page: rig.layout.tabs[tab])
                        .scaleEffect(s, anchor: .topLeading)
                        .frame(width: rig.layout.width * s, height: rig.layout.height * s)
                        .position(x: geo.size.width / 2, y: rig.layout.height * s / 2)
                }
            }
        }
        .background(Color.black.ignoresSafeArea())
        .onReceive(tick) { _ in rig.refresh() }
        .onChange(of: phase) { _ in rig.save() }
        .statusBar(hidden: true)
        .persistentSystemOverlays(.hidden)
    }

    private var bar: some View {
        HStack(spacing: 14) {
            Button { audio.toggle() } label: {
                Label(audio.running ? "ON" : "OFF", systemImage: "power")
                    .padding(.horizontal, 10).padding(.vertical, 5)
                    .background(audio.running ? Color.orange : Color(white: 0.25)).foregroundColor(.white).cornerRadius(6)
            }
            Picker("Page", selection: $tab) {
                ForEach(Array(rig.layout.tabs.enumerated()), id: \.offset) { i, t in Text(t.name).tag(i) }
            }.pickerStyle(.segmented).frame(maxWidth: 380)
            Menu {
                ForEach(Array(rig.programNames.enumerated()), id: \.offset) { i, n in Button(n) { rig.load(program: i) } }
            } label: { Label(rig.programNames.indices.contains(rig.program) ? rig.programNames[rig.program] : "Preset", systemImage: "list.bullet") }
            Stepper(value: $rig.bpm, in: 40...240, step: 1) { Text("\(Int(rig.bpm)) BPM").monospacedDigit() }.fixedSize()
            Text(audio.status).font(.caption).lineLimit(1).foregroundColor(.gray)
            Spacer(minLength: 0)
        }
        .padding(.horizontal, 12).padding(.vertical, 6)
        .foregroundColor(Color(white: 0.85))
        .background(Color(white: 0.09))
    }
}
