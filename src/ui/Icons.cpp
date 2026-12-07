#include "ui/Icons.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace fh {

static ImU32 C(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

void DrawIcon(ImDrawList* dl, ImVec2 p, float s, Icon icon) {
    auto P = [&](float x, float y) { return ImVec2(p.x + x * s, p.y + y * s); };
    const ImU32 ink = C(52, 36, 22);
    const float lw = std::max(1.f, s * 0.07f);
    switch (icon) {
        case Icon::Coin: {
            // a stack of two gold coins
            dl->AddEllipseFilled(P(0.5f, 0.72f), ImVec2(0.42f * s, 0.16f * s), C(150, 104, 30));
            dl->AddRectFilled(P(0.08f, 0.56f), P(0.92f, 0.72f), C(150, 104, 30));
            dl->AddEllipseFilled(P(0.5f, 0.56f), ImVec2(0.42f * s, 0.16f * s), C(196, 150, 50));
            dl->AddCircleFilled(P(0.5f, 0.38f), 0.33f * s, C(222, 178, 62));
            dl->AddCircle(P(0.5f, 0.38f), 0.33f * s, C(130, 88, 24), 24, lw);
            dl->AddCircle(P(0.5f, 0.38f), 0.22f * s, C(170, 120, 36), 24, lw * 0.8f);
            dl->AddCircleFilled(P(0.42f, 0.3f), 0.06f * s, C(255, 236, 170));
            break;
        }
        case Icon::Soldier: {
            // infantryman with shako and musket
            ImU32 coat = C(44, 66, 132), face = C(236, 200, 160);
            dl->AddLine(P(0.78f, 0.06f), P(0.78f, 0.92f), C(110, 76, 44), lw * 1.4f);            // musket
            dl->AddLine(P(0.78f, 0.02f), P(0.78f, 0.1f), C(200, 200, 210), lw);                  // bayonet
            dl->AddRectFilled(P(0.33f, 0.04f), P(0.63f, 0.22f), C(30, 28, 32), 1.f);          // shako
            dl->AddRectFilled(P(0.30f, 0.20f), P(0.66f, 0.25f), C(30, 28, 32));
            dl->AddCircleFilled(P(0.48f, 0.08f), 0.05f * s, C(220, 40, 40));                       // pompon
            dl->AddCircleFilled(P(0.48f, 0.33f), 0.11f * s, face);
            dl->AddQuadFilled(P(0.24f, 0.46f), P(0.72f, 0.46f), P(0.68f, 0.78f), P(0.28f, 0.78f), coat);
            dl->AddLine(P(0.28f, 0.48f), P(0.66f, 0.74f), C(240, 240, 230), lw);                  // crossbelts
            dl->AddLine(P(0.68f, 0.48f), P(0.30f, 0.74f), C(240, 240, 230), lw);
            dl->AddRectFilled(P(0.30f, 0.78f), P(0.45f, 0.98f), C(225, 225, 215));             // trousers
            dl->AddRectFilled(P(0.51f, 0.78f), P(0.66f, 0.98f), C(225, 225, 215));
            dl->AddLine(P(0.70f, 0.52f), P(0.78f, 0.6f), coat, lw * 2);                            // arm on musket
            break;
        }
        case Icon::Prestige: {
            // laurel wreath around a gold star
            for (int side = -1; side <= 1; side += 2)
                for (int i = 0; i < 5; ++i) {
                    float t = 1.75f + i * 0.6f;   // 100..240 degrees: the left half of a ring
                    float x = std::cos(t) * 0.38f, y = std::sin(t) * 0.38f;
                    float rot = t + 1.5708f;
                    if (side > 0) { x = -x; rot = 3.14159f - rot; }
                    dl->AddEllipseFilled(P(0.5f + x, 0.52f + y), ImVec2(0.11f * s, 0.05f * s), C(70, 120, 50), rot);
                }
            ImVec2 pts[10];
            for (int i = 0; i < 10; ++i) {
                float a = -1.5708f + i * 3.14159f / 5;
                float r = (i % 2 == 0 ? 0.27f : 0.11f) * s;
                pts[i] = ImVec2(p.x + 0.5f * s + std::cos(a) * r, p.y + 0.47f * s + std::sin(a) * r);
            }
            ImVec2 c = P(0.5f, 0.47f);
            for (int i = 0; i < 10; ++i) dl->AddTriangleFilled(c, pts[i], pts[(i + 1) % 10], C(226, 176, 46));
            dl->AddPolyline(pts, 10, C(140, 94, 20), ImDrawFlags_Closed, lw * 0.8f);
            break;
        }
        case Icon::Stability: {
            // a classical column
            ImU32 stone = C(214, 206, 188), shade = C(150, 140, 120);
            dl->AddRectFilled(P(0.14f, 0.06f), P(0.86f, 0.16f), stone);
            dl->AddRectFilled(P(0.22f, 0.16f), P(0.78f, 0.22f), shade);
            dl->AddRectFilled(P(0.28f, 0.22f), P(0.72f, 0.80f), stone);
            for (float x : {0.38f, 0.5f, 0.62f}) dl->AddLine(P(x, 0.24f), P(x, 0.78f), shade, lw);
            dl->AddRectFilled(P(0.22f, 0.80f), P(0.78f, 0.86f), shade);
            dl->AddRectFilled(P(0.12f, 0.86f), P(0.88f, 0.96f), stone);
            dl->AddRect(P(0.12f, 0.06f), P(0.88f, 0.96f), C(0, 0, 0, 0));
            dl->AddRect(P(0.28f, 0.22f), P(0.72f, 0.80f), ink, 0, 0, lw * 0.7f);
            dl->AddRect(P(0.14f, 0.06f), P(0.86f, 0.16f), ink, 0, 0, lw * 0.7f);
            dl->AddRect(P(0.12f, 0.86f), P(0.88f, 0.96f), ink, 0, 0, lw * 0.7f);
            break;
        }
        case Icon::Literacy: {
            // an open book
            ImU32 page = C(248, 240, 220), cover = C(120, 40, 30);
            dl->AddQuadFilled(P(0.02f, 0.26f), P(0.5f, 0.34f), P(0.5f, 0.92f), P(0.02f, 0.84f), cover);
            dl->AddQuadFilled(P(0.98f, 0.26f), P(0.5f, 0.34f), P(0.5f, 0.92f), P(0.98f, 0.84f), cover);
            dl->AddQuadFilled(P(0.07f, 0.18f), P(0.5f, 0.28f), P(0.5f, 0.84f), P(0.07f, 0.76f), page);
            dl->AddQuadFilled(P(0.93f, 0.18f), P(0.5f, 0.28f), P(0.5f, 0.84f), P(0.93f, 0.76f), page);
            dl->AddLine(P(0.5f, 0.28f), P(0.5f, 0.86f), ink, lw);
            for (int i = 0; i < 4; ++i) {
                float y = 0.34f + i * 0.1f;
                dl->AddLine(P(0.14f, y), P(0.42f, y + 0.05f), C(120, 110, 90), lw * 0.7f);
                dl->AddLine(P(0.58f, y + 0.05f), P(0.86f, y), C(120, 110, 90), lw * 0.7f);
            }
            break;
        }
        case Icon::Research: {
            // a glass flask with a bubbling liquid
            ImVec2 body[6] = {P(0.40f, 0.08f), P(0.60f, 0.08f), P(0.60f, 0.38f), P(0.88f, 0.90f), P(0.12f, 0.90f), P(0.40f, 0.38f)};
            dl->AddConvexPolyFilled(body + 2, 4, C(200, 225, 230, 160));
            dl->AddRectFilled(body[0], body[2], C(200, 225, 230, 160));
            dl->AddQuadFilled(P(0.27f, 0.62f), P(0.73f, 0.62f), P(0.88f, 0.90f), P(0.12f, 0.90f), C(70, 150, 90));
            dl->AddPolyline(body, 6, ink, ImDrawFlags_Closed, lw);
            dl->AddLine(P(0.34f, 0.08f), P(0.66f, 0.08f), ink, lw * 1.5f);
            dl->AddCircleFilled(P(0.45f, 0.72f), 0.04f * s, C(200, 240, 200));
            dl->AddCircleFilled(P(0.58f, 0.78f), 0.03f * s, C(200, 240, 200));
            dl->AddCircle(P(0.56f, 0.5f), 0.04f * s, C(70, 150, 90), 12, lw * 0.7f);
            break;
        }
        case Icon::WarExhaustion: {
            // a wooden grave cross on a mound
            dl->AddEllipseFilled(P(0.5f, 0.92f), ImVec2(0.44f * s, 0.12f * s), C(110, 90, 50));
            dl->AddRectFilled(P(0.43f, 0.08f), P(0.57f, 0.88f), C(120, 80, 45));
            dl->AddRectFilled(P(0.20f, 0.26f), P(0.80f, 0.38f), C(120, 80, 45));
            dl->AddRect(P(0.43f, 0.08f), P(0.57f, 0.88f), ink, 0, 0, lw * 0.7f);
            dl->AddRect(P(0.20f, 0.26f), P(0.80f, 0.38f), ink, 0, 0, lw * 0.7f);
            dl->AddCircle(P(0.5f, 0.32f), 0.14f * s, C(70, 110, 50), 16, lw);   // a wreath
            break;
        }
        case Icon::Infamy: {
            // a burning flame
            dl->AddCircleFilled(P(0.5f, 0.66f), 0.3f * s, C(200, 50, 20));
            dl->AddTriangleFilled(P(0.22f, 0.58f), P(0.78f, 0.58f), P(0.52f, 0.02f), C(200, 50, 20));
            dl->AddTriangleFilled(P(0.20f, 0.66f), P(0.36f, 0.5f), P(0.18f, 0.28f), C(200, 50, 20));
            dl->AddCircleFilled(P(0.5f, 0.72f), 0.18f * s, C(245, 150, 30));
            dl->AddTriangleFilled(P(0.34f, 0.68f), P(0.66f, 0.68f), P(0.48f, 0.3f), C(245, 150, 30));
            dl->AddCircleFilled(P(0.5f, 0.78f), 0.09f * s, C(255, 230, 120));
            break;
        }
        case Icon::Calendar: {
            dl->AddRectFilled(P(0.08f, 0.14f), P(0.92f, 0.94f), C(248, 240, 220), 2.f);
            dl->AddRectFilled(P(0.08f, 0.14f), P(0.92f, 0.36f), C(150, 40, 30), 2.f);
            dl->AddRect(P(0.08f, 0.14f), P(0.92f, 0.94f), ink, 2.f, 0, lw);
            dl->AddLine(P(0.3f, 0.04f), P(0.3f, 0.22f), ink, lw * 1.5f);
            dl->AddLine(P(0.7f, 0.04f), P(0.7f, 0.22f), ink, lw * 1.5f);
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) dl->AddRectFilled(P(0.16f + c * 0.18f, 0.45f + r * 0.16f), P(0.26f + c * 0.18f, 0.53f + r * 0.16f), C(120, 100, 80));
            break;
        }
        case Icon::Factory: {
            dl->AddRectFilled(P(0.06f, 0.5f), P(0.94f, 0.94f), C(150, 80, 60));
            dl->AddTriangleFilled(P(0.06f, 0.5f), P(0.36f, 0.5f), P(0.06f, 0.32f), C(150, 80, 60));
            dl->AddRectFilled(P(0.68f, 0.12f), P(0.82f, 0.5f), C(120, 64, 48));
            dl->AddCircleFilled(P(0.8f, 0.06f), 0.06f * s, C(150, 150, 150, 180));
            for (int i = 0; i < 3; ++i) dl->AddRectFilled(P(0.16f + i * 0.24f, 0.62f), P(0.28f + i * 0.24f, 0.76f), C(250, 220, 120));
            dl->AddRect(P(0.06f, 0.5f), P(0.94f, 0.94f), ink, 0, 0, lw * 0.7f);
            break;
        }
        case Icon::Swords: {
            ImU32 blade = C(210, 212, 220), hilt = C(170, 130, 50);
            dl->AddLine(P(0.12f, 0.12f), P(0.84f, 0.84f), blade, lw * 2.2f);
            dl->AddLine(P(0.88f, 0.12f), P(0.16f, 0.84f), blade, lw * 2.2f);
            dl->AddLine(P(0.64f, 0.82f), P(0.82f, 0.64f), hilt, lw * 2);
            dl->AddLine(P(0.36f, 0.82f), P(0.18f, 0.64f), hilt, lw * 2);
            dl->AddCircleFilled(P(0.9f, 0.9f), 0.07f * s, hilt);
            dl->AddCircleFilled(P(0.1f, 0.9f), 0.07f * s, hilt);
            break;
        }
        case Icon::Infantry: {
            // three soldiers in a rank with shouldered muskets
            for (int k = 0; k < 3; ++k) {
                float ox = 0.18f + k * 0.29f, oy = 0.08f + (k % 2) * 0.04f;
                dl->AddLine(P(ox + 0.12f, oy), P(ox + 0.12f, oy + 0.62f), C(110, 76, 44), lw);
                dl->AddRectFilled(P(ox - 0.07f, oy + 0.06f), P(ox + 0.07f, oy + 0.18f), C(30, 28, 32));
                dl->AddCircleFilled(P(ox, oy + 0.24f), 0.065f * s, C(236, 200, 160));
                dl->AddRectFilled(P(ox - 0.09f, oy + 0.31f), P(ox + 0.09f, oy + 0.62f), C(44, 66, 132));
                dl->AddLine(P(ox - 0.08f, oy + 0.33f), P(ox + 0.08f, oy + 0.58f), C(240, 240, 230), lw * 0.6f);
                dl->AddRectFilled(P(ox - 0.08f, oy + 0.62f), P(ox + 0.08f, oy + 0.86f), C(225, 225, 215));
            }
            break;
        }
        case Icon::Cavalry: {
            // a horseman
            ImU32 horse = C(120, 78, 45);
            dl->AddEllipseFilled(P(0.46f, 0.62f), ImVec2(0.3f * s, 0.13f * s), horse);
            dl->AddQuadFilled(P(0.68f, 0.56f), P(0.80f, 0.30f), P(0.92f, 0.36f), P(0.78f, 0.62f), horse);   // neck
            dl->AddEllipseFilled(P(0.90f, 0.34f), ImVec2(0.08f * s, 0.05f * s), horse, 0.5f);               // head
            for (float x : {0.24f, 0.34f, 0.58f, 0.68f}) dl->AddLine(P(x, 0.68f), P(x + (x < 0.5f ? -0.04f : 0.04f), 0.94f), horse, lw * 1.3f);
            dl->AddLine(P(0.16f, 0.58f), P(0.06f, 0.78f), C(60, 40, 25), lw * 1.5f);                        // tail
            dl->AddRectFilled(P(0.38f, 0.24f), P(0.54f, 0.52f), C(44, 66, 132));                            // rider
            dl->AddCircleFilled(P(0.46f, 0.18f), 0.07f * s, C(236, 200, 160));
            dl->AddRectFilled(P(0.39f, 0.03f), P(0.53f, 0.13f), C(30, 28, 32));
            dl->AddLine(P(0.52f, 0.30f), P(0.74f, 0.04f), C(210, 212, 220), lw * 1.2f);                     // sabre
            break;
        }
        case Icon::Artillery: {
            // a field gun
            dl->AddQuadFilled(P(0.18f, 0.48f), P(0.92f, 0.30f), P(0.94f, 0.40f), P(0.22f, 0.60f), C(50, 50, 56));   // barrel
            dl->AddCircleFilled(P(0.92f, 0.35f), 0.05f * s, C(30, 30, 34));
            dl->AddLine(P(0.30f, 0.62f), P(0.04f, 0.86f), C(110, 76, 44), lw * 2.2f);                                  // trail
            dl->AddCircleFilled(P(0.38f, 0.66f), 0.24f * s, C(120, 80, 45));                                           // wheel
            dl->AddCircle(P(0.38f, 0.66f), 0.24f * s, C(60, 40, 22), 20, lw * 1.2f);
            for (int k = 0; k < 4; ++k) {
                float a = k * 0.785f;
                dl->AddLine(P(0.38f + std::cos(a) * 0.22f, 0.66f + std::sin(a) * 0.22f), P(0.38f - std::cos(a) * 0.22f, 0.66f - std::sin(a) * 0.22f),
                            C(60, 40, 22), lw * 0.8f);
            }
            dl->AddCircleFilled(P(0.38f, 0.66f), 0.05f * s, C(60, 40, 22));
            break;
        }
        default: break;
    }
}

void IconItem(Icon icon, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    DrawIcon(ImGui::GetWindowDrawList(), p, size, icon);
    ImGui::Dummy(ImVec2(size, size));
}

}  // namespace fh
