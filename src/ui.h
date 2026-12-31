// Drawing: one calm style for the menu, the garage and the HUD. Included once, inside the plugin's namespace.
// Coordinates are shares of the window, sizes shares of its height; W() turns a height into a width.

constexpr uint32_t kPanel = 0x0E1117EB, kEdge = 0xFFFFFF17, kRow = 0xFFFFFF17, kWhite = 0xFFFFFFFF, kText = 0xDFE4ECFF, kDim = 0x939DADFF, kFaint = 0x626C7CFF,
                   kBlue = 0x5B9DFFFF, kGreen = 0x4AD395FF, kAmber = 0xFFBE55FF, kRed = 0xFF6B6BFF;
float g_aspect = 16.0f / 9;
constexpr float midText(float mid, float size) { return mid - size * 0.729f; }  // the y that centres a line's capitals on MID

void readAspect() {
    static double next = -1;
    if (g_clock < next) return;
    next = g_clock + 1;
    const HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    RECT r;
    if (pid == GetCurrentProcessId() && GetClientRect(w, &r) && r.right > 200 && r.bottom > 200) g_aspect = float(r.right) / float(r.bottom);
}
float W(float h) { return h / g_aspect; }
// Everything below draws through this: the menu is laid out once and shown at any size.
struct View { float x = 0, y = 0, k = 1; } g_view;
struct Within {
    View was = g_view;
    explicit Within(View v) { g_view = v; }
    ~Within() { g_view = was; }
};
uint32_t fade(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFF) * clampf(a, 0, 1)); }
uint32_t tint(uint32_t c, uint32_t alpha) { return (c & 0xFFFFFF00u) | alpha; }

void box(float x, float y, float w, float h, float r, uint32_t c) {
    if ((c & 0xFF) == 0 || w <= 0 || h <= 0) return;
    r = std::min({r, h / 2, w * g_aspect / 2});
    constexpr int kSteps = 6;
    float xy[(kSteps + 1) * 4 * 2];
    int n = 0;
    const float rx = W(r);
    const float cx[4] = {x + w - rx, x + rx, x + rx, x + w - rx}, cy[4] = {y + h - r, y + h - r, y + r, y + r};
    for (int q = 0; q < 4; ++q) {
        for (int i = 0; i <= kSteps; ++i) {
            const float a = (float(q) + float(i) / kSteps) * kPi / 2;
            xy[n++] = g_view.x + g_view.k * (cx[q] + rx * std::cos(a));
            xy[n++] = g_view.y + g_view.k * (cy[q] + r * std::sin(a));
        }
    }
    drawPoly(xy, n / 2, c);
}
// A panel: dark glass with a hairline of light around it.
void panel(float x, float y, float w, float h, float a = 1) {
    constexpr float e = 0.0011f;
    box(x - W(e), y - e, w + W(e) * 2, h + e * 2, 0.0151f, fade(kEdge, a));
    box(x, y, w, h, 0.014f, fade(kPanel, a));
}
void bar(float x, float y, float w, float h, float v, uint32_t c, float a = 1) {
    box(x, y, w, h, h / 2, fade(0xFFFFFF20, a));
    if (v > 0.01f) box(x, y, std::max(W(h), w * clampf(v, 0, 1)), h, h / 2, fade(c, a));
}
float textWidth(const std::string& s, float size) { return getTextWidth(s.c_str(), size * g_view.k) / g_view.k; }
void text(const std::string& s, float x, float y, float size, uint32_t c, int align = 0) { if (!s.empty()) drawText(s.c_str(), g_view.x + g_view.k * x, g_view.y + g_view.k * y, size * g_view.k, c, align); }
void line(float x0, float y0, float x1, float y1, float width, uint32_t c) {
    drawLine(g_view.x + g_view.k * x0, g_view.y + g_view.k * y0, g_view.x + g_view.k * x1, g_view.y + g_view.k * y1, width * g_view.k, c);
}

std::string fitText(const std::string& s, float size, float width) {
    if (textWidth(s, size) <= width) return s;
    std::string t = s;
    while (!t.empty() && textWidth(t + "...", size) > width) t.pop_back();
    return t + "...";
}
std::vector<std::string> wrapText(const std::string& s, float size, float width, size_t maxLines) {
    std::vector<std::string> out(1);
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find(' ', i);
        if (e == std::string::npos) e = s.size();
        const std::string word = s.substr(i, e - i), next = out.back().empty() ? word : out.back() + " " + word;
        if (!out.back().empty() && textWidth(next, size) > width) {
            if (out.size() == maxLines) {
                out.back() = fitText(out.back() + " " + s.substr(i), size, width);
                return out;
            }
            out.push_back(word);
        } else {
            out.back() = next;
        }
        i = e + 1;
    }
    return out;
}
// A key, drawn as one: its width.
float keycap(const std::string& key, float x, float mid, float size, float a = 1) {
    const float h = size * 1.55f, w = std::max(W(h), textWidth(key, size) + W(size * 0.9f));
    box(x, mid - h / 2, w, h, 0.005f, fade(0xFFFFFF2E, a));
    text(key, x + w / 2, midText(mid, size), size, fade(kWhite, a), 1);
    return w;
}
// Keys and what they do, in a row.
struct Hint { std::string key, what; };
float hintsWidth(const std::vector<Hint>& hints, float size) {
    float w = 0;
    for (const Hint& h : hints) w += std::max(W(size * 1.55f), textWidth(h.key, size) + W(size * 0.9f)) + W(0.008f) + textWidth(h.what, size) + W(0.022f);
    return std::max(0.0f, w - W(0.022f));
}
void drawHints(const std::vector<Hint>& hints, float x, float mid, float size, float a = 1) {
    for (const Hint& h : hints) {
        x += keycap(h.key, x, mid, size, a) + W(0.008f);
        text(h.what, x, midText(mid, size), size, fade(kDim, a));
        x += textWidth(h.what, size) + W(0.022f);
    }
}
float chip(const std::string& s, float right, float mid, uint32_t c, float a = 1) {  // a small status label, by its right edge
    const float w = textWidth(s, 0.0145f) + W(0.024f), h = 0.025f;
    box(right - w, mid - h / 2, w, h, h / 2, fade(tint(c, 0x2E), a));
    text(s, right - w / 2, midText(mid, 0.0145f), 0.0145f, fade(c, a), 1);
    return w;
}
uint32_t toneColour(Tone t) { return t == Tone::Good ? kGreen : t == Tone::Bad ? kRed : kBlue; }

// ---------------------------------------------------------------------------------------------- the menu's size

constexpr int kSizeMin = 60, kSizeMax = 140, kSizeStep = 10;
constexpr float kMenuW = 0.52f, kMenuY = 0.06f;  // the menu's width at 100%, and where its top is
float menuScale() { return float(S.size) / 100; }
// The menu and the garage panel are laid out from 0, 0 at 100%; this shows them at their place and size. SLIDE: off to the side.
View menuView(float slide = 0) {
    const float w = W(kMenuW) * menuScale();
    return {S.right ? 1 - W(0.04f) - w + slide : W(0.04f) - slide, kMenuY, menuScale()};
}
void sizeStep(int by) { S.size = std::clamp(S.size + by * kSizeStep, kSizeMin, kSizeMax); }
