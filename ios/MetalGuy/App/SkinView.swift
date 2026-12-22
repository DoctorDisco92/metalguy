import SwiftUI
import UIKit

/// Loads the skin pictures (the same ones the MPC screen uses) once.
enum Skin {
    private static var cache: [String: UIImage] = [:]
    static func image(_ name: String) -> UIImage? {
        if let i = cache[name] { return i }
        guard let url = Bundle.main.url(forResource: name, withExtension: nil, subdirectory: "skin"),
              let img = UIImage(contentsOfFile: url.path) else { return nil }
        cache[name] = img; return img
    }
}

struct SkinPage: View {
    @ObservedObject var rig: Rig
    let page: Layout.Page

    var body: some View {
        ZStack(alignment: .topLeading) {
            Color(red: 0.075, green: 0.071, blue: 0.067)
            ForEach(Array(page.items.enumerated()), id: \.offset) { _, it in
                switch it.t {
                case "img": PictureView(name: it.f ?? "", item: it)
                case "btn": ButtonView(rig: rig, item: it)
                case "knob": KnobView(rig: rig, item: it)
                default: EmptyView()
                }
            }
        }
        .frame(width: rig.layout.width, height: rig.layout.height, alignment: .topLeading)
        .clipped()
    }
}

private struct PictureView: View {
    let name: String
    let item: Layout.Item
    var body: some View {
        if let img = Skin.image(name) {
            Image(uiImage: img).resizable().interpolation(.high)
                .frame(width: item.w, height: item.h)
                .offset(x: item.x, y: item.y)
                .allowsHitTesting(false)
        }
    }
}

/// Same rule as the MPC: a switch shows its "on" picture when it is on; in a group (n > 1) the button whose position matches the value.
private struct ButtonView: View {
    @ObservedObject var rig: Rig
    let item: Layout.Item

    private var active: Bool {
        let v = rig.value(item.p ?? -1); let n = item.n ?? 1
        return n <= 1 ? v > 0.5 : Int((v * Float(n - 1)).rounded()) == (item.id ?? 0)
    }

    var body: some View {
        let name = active ? item.on : item.off
        ZStack {
            if let name = name, let img = Skin.image(name) {
                Image(uiImage: img).resizable().interpolation(.high)
            }
            Color.clear.contentShape(Rectangle())
        }
        .frame(width: item.w, height: item.h)
        .offset(x: item.x, y: item.y)
        .allowsHitTesting(item.touch ?? false)
        .onTapGesture {
            guard let p = item.p else { return }
            let n = item.n ?? 1
            if n <= 1 { rig.set(p, rig.value(p) > 0.5 ? 0 : 1) }
            else { rig.set(p, Float(item.id ?? 0) / Float(n - 1)) }
        }
    }
}

/// A knob: drag up or down. The name is part of the picture behind it, the read-out is the parameter's own text.
private struct KnobView: View {
    @ObservedObject var rig: Rig
    let item: Layout.Item
    @State private var start: Float?

    var body: some View {
        let p = item.p ?? -1
        let v = Double(rig.value(p))
        let d = item.dial ?? [0, 0, 48, 48], t = item.val ?? [0, 52, 60, 20]
        ZStack(alignment: .topLeading) {
            Dial(value: v).frame(width: d[2], height: d[3]).offset(x: d[0], y: d[1])
            Text(rig.text(p))
                .font(.system(size: item.fs ?? 14, weight: .semibold, design: .rounded))
                .foregroundColor(Color(red: 0.92, green: 0.88, blue: 0.82))
                .minimumScaleFactor(0.6).lineLimit(1)
                .frame(width: t[2], height: t[3])
                .offset(x: t[0], y: t[1])
        }
        .frame(width: item.w, height: item.h, alignment: .topLeading)
        .contentShape(Rectangle())
        .offset(x: item.x, y: item.y)
        .gesture(DragGesture(minimumDistance: 0)
            .onChanged { g in
                if start == nil { start = rig.value(p) }
                rig.set(p, (start ?? 0) - Float(g.translation.height / 220))
            }
            .onEnded { _ in start = nil })
    }
}

private struct Dial: View {
    let value: Double
    private func point(_ c: CGPoint, _ r: CGFloat, _ deg: Double) -> CGPoint {
        CGPoint(x: c.x + r * CGFloat(cos(deg * .pi / 180)), y: c.y + r * CGFloat(sin(deg * .pi / 180)))
    }
    var body: some View {
        GeometryReader { geo in
            let s = min(geo.size.width, geo.size.height); let c = CGPoint(x: geo.size.width / 2, y: geo.size.height / 2)
            let r = s / 2 - 1
            let ang = 135 + 270 * max(0, min(1, value))
            ZStack {
                Circle().fill(LinearGradient(colors: [Color(white: 0.30), Color(white: 0.10)], startPoint: .top, endPoint: .bottom))
                    .frame(width: s * 0.72, height: s * 0.72).position(c)
                Path { p in
                    p.move(to: point(c, r, 135))
                    for k in 1...54 { p.addLine(to: point(c, r, 135 + 270 * Double(k) / 54)) }
                }.stroke(Color(white: 0.22), style: StrokeStyle(lineWidth: max(2, s * 0.07), lineCap: .round))
                Path { p in
                    p.move(to: point(c, r, 135))
                    let steps = max(1, Int(54 * value))
                    for k in 1...steps { p.addLine(to: point(c, r, 135 + 270 * Double(k) / 54)) }
                }.stroke(Color(red: 0.93, green: 0.52, blue: 0.16), style: StrokeStyle(lineWidth: max(2, s * 0.07), lineCap: .round))
                Path { p in p.move(to: point(c, s * 0.12, ang)); p.addLine(to: point(c, s * 0.34, ang)) }
                    .stroke(Color.white, style: StrokeStyle(lineWidth: max(2, s * 0.06), lineCap: .round))
            }
        }
    }
}
