// SWF / Scaleform GFX reader + offline vector rasterizer (T-HUD).
// Reads the user's own Skyrim interface movies (hudmenu.gfx, fonts_en.swf, ...) at conversion time so the
// HUD can be baked into texture atlases + layout tables. No ActionScript is executed: the display list of each
// sprite frame is replayed from PlaceObject/RemoveObject tags only.
// Supported: DefineShape 1-4 (solid / linear / radial / focal gradients, bitmap fills, line styles incl.
// LineStyle2 with fill), DefineSprite (all frames, frame labels), PlaceObject 1-3 (matrix, colour transform,
// name, clip depth, ratio), RemoveObject 1/2, DefineEditText, DefineText 1/2, DefineFont 2/3 (+ alignment
// zones ignored), DefineFontName, ExportAssets, ImportAssets 1/2, Scaleform DefineExternalImage2 (1009)
// and DefineExternalImage (1001). Morph shapes, video, sound, filters and blend modes are ignored.
#pragma once

#include <osk/types.h>

#include <map>
#include <string>
#include <vector>

namespace oska {

struct SwfMatrix {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;  // x' = a*x + c*y + tx, y' = b*x + d*y + ty (twips)
    SwfMatrix mul(const SwfMatrix &o) const;           // this * o (apply o first)
    SwfMatrix inverse() const;
    void apply(float x, float y, float &ox, float &oy) const {
        ox = a * x + c * y + tx;
        oy = b * x + d * y + ty;
    }
};

struct SwfCxform {
    float mul[4] = {1, 1, 1, 1};  // r g b a
    float add[4] = {0, 0, 0, 0};  // 0..255 units
    SwfCxform mul_with(const SwfCxform &inner) const;  // this applied after inner
};

struct SwfRect {
    float xmin = 0, xmax = 0, ymin = 0, ymax = 0;  // twips
};

struct SwfGradStop {
    u8 ratio = 0;
    u32 rgba = 0;  // R in byte 0
};

struct SwfFill {
    u8 type = 0;  // 0x00 solid, 0x10 linear, 0x12 radial, 0x13 focal, 0x40..0x43 bitmap
    u32 rgba = 0xff000000u;
    std::vector<SwfGradStop> stops;
    float focal = 0;
    u8 spread = 0;  // 0 pad, 1 reflect, 2 repeat
    SwfMatrix m;
    u16 bitmap = 0;
};

struct SwfLine {
    float width = 20;  // twips
    u32 rgba = 0xff000000u;
    bool has_fill = false;
    SwfFill fill;
};

struct SwfEdge {
    float x0, y0, cx, cy, x1, y1;  // twips; straight edges have cx,cy at the midpoint
    bool quad;
    s32 fill0, fill1, line;  // global style indices into SwfShape::fills / lines, -1 = none
};

struct SwfShape {
    u16 id = 0;
    SwfRect bounds;
    std::vector<SwfFill> fills;
    std::vector<SwfLine> lines;
    std::vector<SwfEdge> edges;
};

struct SwfPlace {
    u16 depth = 0;
    u16 id = 0;
    SwfMatrix m;
    SwfCxform cx;
    std::string name;
    u16 clip_depth = 0;
    u16 ratio = 0;
    bool visible = true;
    u8 blend = 0;               // PlaceObject3 blend mode (0/1 normal, 3 multiply, 4 screen, 8 add, ...)
    std::vector<u8> construct;  // clip event code that runs before the clip's class (component parameters)
    std::vector<u8> filters;    // kinds of the filters on it (0 drop shadow, 1 blur, 2 glow, 6 colour matrix)
    u32 shadow = 0;             // the drop shadow's colour, RGBA bytes; 0 none
    float shadow_x = 0, shadow_y = 0, shadow_blur = 0, shadow_strength = 0;  // px
};

struct SwfSprite {
    u16 id = 0;
    u16 frame_count = 0;
    std::vector<std::map<u16, SwfPlace>> frames;  // display list after each ShowFrame, keyed by depth
    std::map<std::string, u32> labels;            // frame label -> frame index (0-based)
};

struct SwfGlyph {
    std::vector<SwfEdge> edges;  // EM square 1024 units (font3: 20480); fill style 1 = glyph
    u16 code = 0;
    float advance = 0;
    SwfRect bounds;
};

struct SwfFont {
    u16 id = 0;
    std::string name;       // DefineFont2/3 name (what fontconfig.txt maps to)
    std::string full_name;  // DefineFontName
    bool font3 = false;
    bool bold = false, italic = false;
    float ascent = 0, descent = 0, leading = 0;  // font units (EM 1024, font3 20480)
    std::vector<SwfGlyph> glyphs;
    std::map<u32, float> kerning;  // (code1 << 16 | code2) -> adjustment, font units
    float em() const { return font3 ? 20480.f : 1024.f; }
};

struct SwfEditText {
    u16 id = 0;
    SwfRect bounds;
    u16 font = 0;
    std::string font_class;  // DefineEditText with HasFontClass
    float height = 240;      // twips
    u32 rgba = 0xffffffffu;
    u8 align = 0;  // 0 left 1 right 2 center 3 justify
    float left_margin = 0, right_margin = 0, indent = 0, leading = 0;
    bool html = false, multiline = false, word_wrap = false;
    std::string var, text;
    float letter_spacing = 0;  // HTML <font letterSpacing="px">: stage px added after every glyph (T-HUD2)
    bool kerning = false;      // HTML <font kerning="1">: apply the font's kerning pairs (T-HUD2)
};

struct SwfTextRecord {
    u16 font = 0;
    float height = 0;  // twips
    u32 rgba = 0xffffffffu;
    float x = 0, y = 0;
    std::vector<std::pair<u32, float>> glyphs;  // glyph index, advance (twips)
};

struct SwfText {
    u16 id = 0;
    SwfRect bounds;
    SwfMatrix m;
    std::vector<SwfTextRecord> records;
};

struct SwfImage {
    u16 id = 0;
    u32 width = 0, height = 0;  // as declared by the tag (pixels)
    std::string export_name, file;
};

struct SwfImport {
    std::string url;
    u16 id = 0;
    std::string name;
};

struct SwfActionBlock {
    u16 sprite = 0;
    u32 frame = 0;
    bool init = false;
    std::vector<u8> bytes;
};

struct SwfMovie {
    u8 version = 0;
    SwfRect stage;
    float fps = 0;
    std::map<u16, SwfShape> shapes;
    std::map<u16, SwfSprite> sprites;
    std::map<u16, SwfRect> grids;  // DefineScalingGrid: the middle of a clip whose edges keep their size (twips)
    std::map<u16, SwfFont> fonts;
    std::map<u16, SwfEditText> edit_texts;
    std::map<u16, SwfText> texts;
    std::map<u16, SwfImage> images;
    std::map<std::string, u16> exports;
    std::vector<SwfImport> imports;
    SwfSprite root;  // id 0
    std::vector<SwfActionBlock> actions;  // offline inspection; never executed on Vita
    u32 unknown_tags = 0;
    std::map<u16, u32> tag_counts;
};

bool swf_parse(const u8 *data, size_t size, SwfMovie &out, std::string &err);

// ---- rasterizer -------------------------------------------------------------------------------------------
// Float RGBA canvas, premultiplied alpha, row-major, origin top-left. Coordinates passed to the draw calls are
// twips transformed by `m` into pixels (the caller folds the twips->pixel scale into m).
struct SwfCanvas {
    int w = 0, h = 0;
    std::vector<float> px;  // w*h*4 premultiplied rgba 0..1
    void init(int width, int height) {
        w = width;
        h = height;
        px.assign((size_t)w * h * 4, 0.f);
    }
};

struct SwfBitmap {
    u32 w = 0, h = 0;
    std::vector<u8> rgba;  // straight alpha
};

// Resolves movies for imports and bitmaps for image ids. Missing lookups draw nothing.
struct SwfResolver {
    virtual ~SwfResolver() {}
    virtual const SwfBitmap *bitmap(const SwfMovie &mv, u16 id) = 0;
    // A font referenced by id (local or imported); `owner` receives the movie that defines it.
    virtual const SwfFont *font(const SwfMovie &mv, u16 id, const SwfMovie **owner) = 0;
    // An imported character id (ImportAssets): the defining movie + its id there; false = not imported.
    virtual bool import_char(const SwfMovie &mv, u16 id, const SwfMovie **owner, u16 *real_id) = 0;
};

struct SwfDrawOpts {
    u32 frame = 0;                      // frame of the top-level sprite to draw
    std::map<std::string, u32> child_frames;  // instance name -> frame override (nested lookup by name)
    std::map<std::string, std::string> texts; // instance name or variable -> text override for edit texts
    std::vector<std::string> hide;      // instance names not drawn
    const std::map<std::string, std::string> *translate = nullptr;  // "$KEY" -> text (Translate_ENGLISH.txt)
    int samples = 4;                    // supersampling per axis (4 = 16 coverage samples per pixel)
};

// Draws character `id` of `mv` (shape, sprite, edit text, text) with matrix m (twips -> pixels) and colour
// transform cx onto the canvas (source-over).
void swf_draw(SwfCanvas &cv, const SwfMovie &mv, u16 id, const SwfMatrix &m, const SwfCxform &cx,
              SwfResolver &res, const SwfDrawOpts &opt);

// Bounds (twips, in the character's space) of a character, recursing into sprites at frame `frame`.
bool swf_bounds(const SwfMovie &mv, u16 id, u32 frame, SwfResolver &res, SwfRect &out);

// Fills a single glyph's outline (font units) with matrix m (font units -> pixels) into a coverage buffer
// (w*h, 0..1, accumulated with max). Used to build font atlases.
void swf_raster_glyph(const SwfGlyph &g, const SwfMatrix &m, int w, int h, std::vector<float> &cov, int samples);

// Decodes a DDS (BC1/2/3, RGBA8 legacy) top level into straight-alpha RGBA8.
bool swf_decode_dds(const u8 *data, size_t size, SwfBitmap &out, std::string &err);

}  // namespace oska
