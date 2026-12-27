// Original minimap glyphs in 28-unit monster icon coordinates. Draw from back to front.
#pragma once

enum Badge { FIGHT, RAGE, TIRED, SKULL };

static void draw_badge(ImDrawList *list, enum Badge badge, float x, float y, float scale, float pulse) {
    static const struct {
        enum Badge badge;
        bool concave;
        unsigned count;
        ImU32 color;
        float xy[26];
    } layers[] = {
        {FIGHT, false, 8, 0xff1a1313u, {
            -8, -4.5f, 8, -4.5f, 8, -1.5f, 6, 2.5f, 3, 4.5f,
            -3, 4.5f, -6, 2.5f, -8, -1.5f}},
        {FIGHT, false, 8, 0xff32ceffu, {
            -6.4f, -3.1f, 6.4f, -3.1f, 6.4f, -1.5f, 5, 1.3f, 2.4f, 3,
            -2.4f, 3, -5, 1.3f, -6.4f, -1.5f}},
        {FIGHT, false, 8, 0xff1a1313u, {
            -3.7f, -3.5f, 3.7f, -3.5f, 3.7f, -0.7f, 2.6f, 1, 1, 1.8f,
            -1, 1.8f, -2.6f, 1, -3.7f, -0.7f}},
        {FIGHT, false, 5, 0xff9bf6ffu, {
            -1.1f, -3.5f, 1.1f, -3.5f, 1.1f, -0.4f, 0, 0.3f, -1.1f, -0.4f}},
        {RAGE, true, 8, 0xff1a1313u, {
            -8, -5.3f, 0, -3.3f, 8, -5.3f, 7, 0.5f, 4.9f, 3.7f,
            0, 5.3f, -4.9f, 3.7f, -7, 0.5f}},
        {RAGE, true, 8, 0xff4050ffu, {
            -6.1f, -3.3f, 0, -1.8f, 6.1f, -3.3f, 5.5f, 0, 3.9f, 2.4f,
            0, 3.7f, -3.9f, 2.4f, -5.5f, 0}},
        {RAGE, true, 8, 0xff1a1313u, {
            -3.9f, -2.9f, 0, -2.1f, 3.9f, -2.9f, 3.2f, 0.3f, 2, 1.7f,
            0, 2.5f, -2, 1.7f, -3.2f, 0.3f}},
        {RAGE, false, 5, 0xff92b3ffu, {
            -1, -2.2f, 1, -2.2f, 1, 0, 0, 1, -1, 0}},
        {TIRED, false, 11, 0xff1a1313u, {
            0, -7.5f, 4.7f, -1.7f, 6, 1.1f, 5.8f, 3.5f, 4.3f, 6,
            1.7f, 7.5f, -1.7f, 7.5f, -4.3f, 6, -5.8f, 3.5f, -6, 1.1f,
            -4.7f, -1.7f}},
        {TIRED, false, 10, 0xffffca4eu, {
            0, -5, 3.5f, -0.7f, 4.5f, 1.5f, 4.2f, 3.5f, 2.4f, 5.5f,
            0, 6.1f, -2.4f, 5.5f, -4.2f, 3.5f, -4.5f, 1.5f, -3.5f, -0.7f}},
        {TIRED, true, 6, 0xfffffbe2u, {
            -1.1f, -1.5f, -1.7f, 1.5f, -0.7f, 3.7f, -2.2f, 3.5f, -3, 1.8f,
            -2.6f, 0.3f}},
        {SKULL, true, 13, 0xff1a1313u, {
            -7, -2.5f, -6, -5, -3.4f, -7, 0, -7.5f, 3.4f, -7,
            6, -5, 7, -2.5f, 7, 0.8f, 4.5f, 3.5f, 4.5f, 7.5f,
            -4.5f, 7.5f, -4.5f, 3.5f, -7, 0.8f}},
        {SKULL, true, 13, 0xffdef9ffu, {
            -5.6f, -2.3f, -4.7f, -4.3f, -2.8f, -5.6f, 0, -6.1f, 2.8f, -5.6f,
            4.7f, -4.3f, 5.6f, -2.3f, 5.6f, 0.3f, 3.1f, 2.8f, 3.1f, 6.1f,
            -3.1f, 6.1f, -3.1f, 2.8f, -5.6f, 0.3f}},
        {SKULL, false, 8, 0xff1a1313u, {
            -4.45f, -1.7f, -3.25f, -2.6f, -1.65f, -2.3f, -0.85f, -1.1f, -1.05f, 0.5f,
            -2.45f, 1.3f, -3.95f, 0.7f, -4.45f, -0.5f}},
        {SKULL, false, 8, 0xff1a1313u, {
            0.85f, -1.7f, 2.05f, -2.6f, 3.65f, -2.3f, 4.45f, -1.1f, 4.25f, 0.5f,
            2.85f, 1.3f, 1.35f, 0.7f, 0.85f, -0.5f}},
        {SKULL, false, 4, 0xff1a1313u, {
            -1.8f, 3.5f, -0.6f, 3.5f, -0.6f, 6.5f, -1.8f, 6.5f}},
        {SKULL, false, 4, 0xff1a1313u, {
            0.6f, 3.5f, 1.8f, 3.5f, 1.8f, 6.5f, 0.6f, 6.5f}},
    };
    for (unsigned i = 0; i < sizeof layers / sizeof layers[0]; ++i) {
        if (layers[i].badge != badge) continue;
        ImVec2_c points[13];
        for (unsigned j = 0; j < layers[i].count; ++j)
            points[j] = (ImVec2_c){x + scale * layers[i].xy[2*j], y + scale * layers[i].xy[2*j+1]};
        ImU32 color = layers[i].color;
        // Vary the red iris alone. The border stays opaque over bright terrain.
        if (badge == RAGE && color == 0xff4050ffu)
            color = 0xff2734c3u + (unsigned)(60 * pulse) + ((unsigned)(28 * pulse) << 8)
                    + ((unsigned)(25 * pulse) << 16);
        if (layers[i].concave) ImDrawList_AddConcavePolyFilled(list, points, layers[i].count, color);
        else ImDrawList_AddConvexPolyFilled(list, points, layers[i].count, color);
    }
}
