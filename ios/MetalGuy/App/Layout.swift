import Foundation

/// The screen description written by tools/gen_ios.py from the same generators as the MPC skin.
struct Layout: Decodable {
    let width: Double
    let height: Double
    let tone: Int
    let tabs: [Page]

    struct Page: Decodable, Identifiable {
        let name: String
        let items: [Item]
        var id: String { name }
    }

    struct Item: Decodable {
        let t: String            // img, btn or knob
        let x: Double, y: Double, w: Double, h: Double
        let f: String?           // img: picture
        let on: String?          // btn: pictures
        let off: String?
        let p: Int?              // btn, knob: parameter
        let id: Int?             // btn: which position of the group this button sets
        let n: Int?              // btn: number of buttons in the group (1 = on/off switch)
        let touch: Bool?
        let dial: [Double]?      // knob: where the dial and the read-out sit inside the component
        let val: [Double]?
        let fs: Double?
    }

    static func load() -> Layout {
        guard let url = Bundle.main.url(forResource: "layout", withExtension: "json"),
              let data = try? Data(contentsOf: url),
              let l = try? JSONDecoder().decode(Layout.self, from: data) else {
            return Layout(width: 1280, height: 628, tone: 0, tabs: [])
        }
        return l
    }
}
