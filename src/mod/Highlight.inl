// Container highlight drawing, included inside ContainerEsp.cpp.
namespace {
void highlight(MinecraftUIRenderContext& ctx, Found const& f, float w, float h, mce::Color const& color) {
    if (!espWhitelist.count(f.key)) return;
    bool  chest = (f.r == 0.50f && f.g == 0.28f) || (f.r == 0.65f && f.b == 0.9f);
    float in = chest ? 0.0625f : 0.0f, top = chest ? 0.875f : 1.0f;

    std::vector<glm::vec2> pts;
    for (int i = 0; i < 8; i++) {
        glm::vec4 p = viewProj
                    * glm::vec4(
                        f.x + ((i & 1) ? 1 - in : in) - camX,
                        f.y + ((i & 2) ? top : 0.0f) - camY,
                        f.z + ((i & 4) ? 1 - in : in) - camZ,
                        1.0f
                    );
        if (p.w < 0.1f) return;
        pts.push_back({(p.x / p.w + 1) * 0.5f * w, (1 - p.y / p.w) * 0.5f * h});
    }
    auto bar = [&](float x0, float y0, float x1, float y1, float alpha) {
        RectangleArea r;
        r._x0 = x0, r._y0 = y0, r._x1 = x1, r._y1 = y1;
        ctx.fillRectangle(r, color, alpha);
    };

    // tint: fill the block's silhouette one thin strip at a time
    auto sorted = pts;
    std::sort(sorted.begin(), sorted.end(), [](auto& a, auto& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    auto turn = [](glm::vec2 o, glm::vec2 a, glm::vec2 b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    std::vector<glm::vec2> hull;
    for (int pass = 0; pass < 2; pass++) {
        size_t start = hull.size();
        for (auto& p : sorted) {
            while (hull.size() >= start + 2 && turn(hull[hull.size() - 2], hull.back(), p) <= 0) hull.pop_back();
            hull.push_back(p);
        }
        hull.pop_back();
        std::reverse(sorted.begin(), sorted.end());
    }
    bool close = std::fabs(float(f.x) - camX) < 32 && std::fabs(float(f.z) - camZ) < 32;
    for (float y = 0; y < (close ? h : 0.0f); y += 3.0f) {
        float left = 1e9f, right = -1e9f, mid = y + 1.5f;
        for (size_t i = 0; i < hull.size(); i++) {
            glm::vec2 a = hull[i], b = hull[(i + 1) % hull.size()];
            if ((a.y <= mid) == (b.y <= mid)) continue;
            float x = a.x + (b.x - a.x) * (mid - a.y) / (b.y - a.y);
            left = std::min(left, x), right = std::max(right, x);
        }
        if (right > left && right > 0 && left < w) bar(left, y, right, y + 3, espFill);
    }

    // edges of the 3D box, drawn as a few short straight pieces
    for (int i = 0; i < 8; i++)
        for (int bit = 1; bit < 8; bit <<= 1) {
            if (i & bit) continue;
            glm::vec2 a = pts[i], d = pts[i | bit] - a;
            bool      wide = std::fabs(d.x) > std::fabs(d.y);
            int       n    = std::min(12, int(wide ? std::fabs(d.y) : std::fabs(d.x)) + 1);
            for (int s = 0; s < n; s++) {
                glm::vec2 p = a + d * (float(s) / n), q = a + d * (float(s + 1) / n), m = (p + q) * 0.5f;
                if (wide) bar(std::min(p.x, q.x), m.y, std::max(p.x, q.x), m.y + 0.6f, espLine);
                else bar(m.x, std::min(p.y, q.y), m.x + 0.6f, std::max(p.y, q.y), espLine);
            }
        }
}
} // namespace
