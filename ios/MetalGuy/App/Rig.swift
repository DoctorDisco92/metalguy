import Foundation
import SwiftUI

/// The sound engine as the screen sees it: parameter values (0...1), the presets and the tempo.
final class Rig: ObservableObject {
    let layout = Layout.load()
    var engine: OpaquePointer?                 // set once the audio unit exists
    @Published private(set) var values: [Float]
    @Published var program = 0
    @Published var bpm: Double = 120 { didSet { if let e = engine { mg_set_bpm(e, Float(bpm)) }; UserDefaults.standard.set(bpm, forKey: "bpm") } }
    private let count = Int(mg_param_count())
    private let key = "mg.params.v2"

    init() {
        values = [Float](repeating: 0, count: Int(mg_param_count()))
        let b = UserDefaults.standard.double(forKey: "bpm"); if b >= 20 { bpm = b }
    }

    func attach(_ e: OpaquePointer) {
        engine = e
        if let saved = UserDefaults.standard.array(forKey: key) as? [Float], saved.count == count {
            mg_set(e, Int32(layout.tone), saved[layout.tone])          // the amp first, so the shared knobs land on the right one
            for i in 0..<count where i != layout.tone { mg_set(e, Int32(i), saved[i]) }
        }
        mg_set_bpm(e, Float(bpm))
        refresh()
    }

    func refresh() {
        guard let e = engine else { return }
        var v = values; var changed = false
        for i in 0..<count { let x = mg_get(e, Int32(i)); if v[i] != x { v[i] = x; changed = true } }
        if changed { values = v }
        let pr = Int(mg_program(e)); if pr != program { program = pr }
    }

    func value(_ p: Int) -> Float { p >= 0 && p < values.count ? values[p] : 0 }

    func set(_ p: Int, _ v: Float) {
        guard let e = engine, p >= 0, p < count else { return }
        mg_set(e, Int32(p), max(0, min(1, v)))
        refresh()
    }

    func text(_ p: Int) -> String {
        guard let e = engine, p >= 0, p < count else { return "" }
        var buf = [CChar](repeating: 0, count: 32)
        mg_param_text(e, Int32(p), &buf)
        return String(cString: buf)
    }

    var programNames: [String] { (0..<Int(mg_program_count())).map { String(cString: mg_program_name(Int32($0))) } }

    func load(program i: Int) {
        guard let e = engine else { return }
        mg_load_program(e, Int32(i)); refresh()
    }

    func save() { UserDefaults.standard.set(values, forKey: key) }
}
