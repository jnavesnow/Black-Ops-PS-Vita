// tools/font.swift: the letters 32..126 of Menlo Bold as grey bitmaps for the test screen -> vita/font.h
import AppKit
let w = 11, h = 20; let f = NSFont(name: "Menlo-Bold", size: 17)!
var out = "// Made by tools/font.swift\nenum { FONT_W = \(w), FONT_H = \(h) };\nstatic const unsigned char g_font[95][\(w*h)] = {\n"
for c in 32...126 {
    let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: w * 4, bitsPerPixel: 32)!
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r)
    NSAttributedString(string: String(UnicodeScalar(UInt8(c))), attributes: [.font: f, .foregroundColor: NSColor.white]).draw(at: NSPoint(x: 0.3, y: 0))
    NSGraphicsContext.current!.flushGraphics()
    var s: [String] = []; for y in 0..<h { for x in 0..<w { s.append(String(r.bitmapData![(y * w + x) * 4 + 3])) } }
    out += "{" + s.joined(separator: ",") + "},\n"
}
out += "};\n"; try! out.write(toFile: CommandLine.arguments[1], atomically: true, encoding: .utf8)
