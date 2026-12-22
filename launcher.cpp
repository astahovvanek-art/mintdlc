// Mint DLC Launcher — native Win32 + GDI+, double-buffered
// Build (MinGW): g++ -O2 -mwindows launcher.cpp -o MintDLC-Launcher.exe -lgdiplus -luser32 -lgdi32 -lole32 -static -municode

#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")

using namespace Gdiplus;

static const int WIN_W = 480;
static const int WIN_H = 720;
static const wchar_t* WIN_TITLE = L"Mint DLC Launcher";

// ===================== СОСТОЯНИЕ =====================
enum class Screen { Loading, Main, Account };

struct AppState {
    Screen screen = Screen::Loading;

    // Загрузка
    float progress = 0.f;
    int   currentStep = -1;
    std::vector<int> stepState;
    bool  running = true;
    bool  done = false;
    bool  cancelled = false;
    float stepTimer = 0.f;

    // Аккаунт (демо)
    std::wstring userName = L"Player";
    std::wstring userEmail = L"player@mintdlc.ru";
    std::wstring userPlan = L"3 Months";
    std::wstring userExpires = L"22.03.2027";
    bool subscribed = true;

    // Кнопки (hit-test)
    RectF btnPlay, btnAccount, btnClose, btnBack, btnLogout;
    bool  hoverPlay = false, hoverAccount = false, hoverClose = false;
    bool  hoverBack = false, hoverLogout = false;

    AppState() { stepState.assign(4, 0); }
};
static AppState g_state;

static ULONGLONG nowMs() { return GetTickCount64(); }

// ===================== УТИЛИТЫ =====================
static void AddRoundedRect(GraphicsPath& path, RectF r, float rad) {
    float d = rad * 2.f;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    path.CloseFigure();
}
static void FillRounded(Graphics& g, RectF r, float rad, Brush& b) {
    GraphicsPath p; AddRoundedRect(p, r, rad); g.FillPath(&b, &p);
}
static void DrawRounded(Graphics& g, RectF r, float rad, Pen& pen) {
    GraphicsPath p; AddRoundedRect(p, r, rad); g.DrawPath(&pen, &p);
}
static bool Hit(RectF r, int x, int y) {
    return x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height;
}

// ===================== ФОН =====================
static void DrawBackground(Graphics& g, float t) {
    SolidBrush bg(Color(255, 0, 0, 0));
    g.FillRectangle(&bg, 0, 0, WIN_W, WIN_H);

    float ox = sinf(t * 0.15f) * 40.f;
    float oy = cosf(t * 0.12f) * 30.f;

    {
        GraphicsPath p; p.AddEllipse(20.f + ox, 20.f + oy, 320.f, 220.f);
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(28, 255, 255, 255));
        Color s[] = { Color(0, 255, 255, 255) }; int c = 1;
        pg.SetSurroundColors(s, &c);
        g.FillPath(&pg, &p);
    }
    {
        GraphicsPath p; p.AddEllipse(WIN_W - 340.f - ox, WIN_H - 300.f - oy, 340.f, 260.f);
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(20, 255, 255, 255));
        Color s[] = { Color(0, 255, 255, 255) }; int c = 1;
        pg.SetSurroundColors(s, &c);
        g.FillPath(&pg, &p);
    }

    Pen grid(Color(8, 255, 255, 255), 1.f);
    for (int x = 0; x < WIN_W; x += 80) g.DrawLine(&grid, x, 0, x, WIN_H);
    for (int y = 0; y < WIN_H; y += 80) g.DrawLine(&grid, 0, y, WIN_W, y);

    GraphicsPath p;
    p.AddRectangle(RectF(-100.f, -100.f, (REAL)(WIN_W + 200), (REAL)(WIN_H + 200)));
    PathGradientBrush pg(&p);
    pg.SetCenterColor(Color(0, 0, 0, 0));
    Color s[] = { Color(200, 0, 0, 0) }; int c = 1;
    pg.SetSurroundColors(s, &c);
    pg.SetCenterPoint(PointF(WIN_W / 2.f, WIN_H / 2.f));
    g.FillPath(&pg, &p);
}

// ===================== ОБЩАЯ КАРТОЧКА =====================
static void DrawCard(Graphics& g, float t) {
    RectF card(24.f, 24.f, (REAL)(WIN_W - 48), (REAL)(WIN_H - 48));
    SolidBrush cardBg(Color(255, 13, 13, 13));
    FillRounded(g, card, 24.f, cardBg);

    BYTE a = (BYTE)(40 + 40 * (0.5f + 0.5f * sinf(t * 1.2f)));
    Pen border(Color(a, 255, 255, 255), 1.f);
    DrawRounded(g, card, 24.f, border);

    Pen inner(Color(255, 26, 26, 26), 1.f);
    DrawRounded(g, RectF(card.X + 1, card.Y + 1, card.Width - 2, card.Height - 2), 23.f, inner);
}

// ===================== ШАПКА =====================
static void DrawHeader(Graphics& g, const wchar_t* badgeText) {
    FontFamily ff(L"Segoe UI");
    Font logoFont(&ff, 22.f, FontStyleBold, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush gray(Color(255, 136, 136, 136));

    g.DrawString(L"MINT", -1, &logoFont, PointF(56, 44), &white);
    RectF sz; g.MeasureString(L"MINT", -1, &logoFont, PointF(0, 0), &sz);
    g.DrawString(L"DLC", -1, &logoFont, PointF(56 + sz.Width - 2, 44), &gray);

    Font badgeFont(&ff, 11.f, FontStyleBold, UnitPixel);
    RectF badgeRect((REAL)(WIN_W - 56 - 130), 46.f, 130.f, 28.f);
    SolidBrush badgeBg(Color(255, 20, 20, 20));
    FillRounded(g, badgeRect, 14.f, badgeBg);
    Pen badgeBorder(Color(255, 26, 26, 26), 1.f);
    DrawRounded(g, badgeRect, 14.f, badgeBorder);

    SolidBrush badgeTxt(Color(255, 136, 136, 136));
    g.DrawString(badgeText, -1, &badgeFont,
        PointF(badgeRect.X + 14, badgeRect.Y + 7), &badgeTxt);
}

// ===================== КНОПКА =====================
static void DrawButton(Graphics& g, RectF r, const wchar_t* text, bool primary, bool hover, bool disabled) {
    FontFamily ff(L"Segoe UI");
    Font font(&ff, 14.f, FontStyleBold, UnitPixel);
    StringFormat sf;
    sf.SetAlignment(StringAlignmentCenter);
    sf.SetLineAlignment(StringAlignmentCenter);

    if (disabled) {
        SolidBrush bg(Color(255, 20, 20, 20));
        FillRounded(g, r, r.Height / 2.f, bg);
        Pen border(Color(255, 26, 26, 26), 1.f);
        DrawRounded(g, r, r.Height / 2.f, border);
        SolidBrush txt(Color(120, 136, 136, 136));
        g.DrawString(text, -1, &font, r, &sf, &txt);
        return;
    }

    if (primary) {
        SolidBrush bg(hover ? Color(255, 240, 240, 240) : Color(255, 255, 255, 255));
        FillRounded(g, r, r.Height / 2.f, bg);
        SolidBrush txt(Color(255, 0, 0, 0));
        g.DrawString(text, -1, &font, r, &sf, &txt);
    } else {
        SolidBrush bg(hover ? Color(255, 30, 30, 30) : Color(255, 13, 13, 13));
        FillRounded(g, r, r.Height / 2.f, bg);
        Pen border(hover ? Color(255, 255, 255, 255) : Color(255, 51, 51, 51), 1.f);
        DrawRounded(g, r, r.Height / 2.f, border);
        SolidBrush txt(Color(255, 255, 255, 255));
        g.DrawString(text, -1, &font, r, &sf, &txt);
    }
}

// ===================== ЭКРАН ЗАГРУЗКИ =====================
static void DrawLoading(Graphics& g, float t) {
    DrawCard(g, t);
    DrawHeader(g, L"ЗАГРУЗКА");

    float cx = WIN_W / 2.f, cy = 190.f;
    float r = 42.f + 3.f * sinf(t * 1.5f);
    for (int i = 0; i < 2; i++) {
        float rr = r + 10.f + i * 10.f;
        Pen ring(Color((BYTE)(60 * (1.f - i * 0.5f)), 255, 255, 255), 1.f);
        g.DrawEllipse(&ring, cx - rr, cy - rr, rr * 2, rr * 2);
    }
    {
        GraphicsPath p; p.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(255, 255, 255, 255));
        Color s[] = { Color(255, 60, 60, 60), Color(255, 13, 13, 13) }; int c = 2;
        pg.SetSurroundColors(s, &c);
        pg.SetCenterPoint(PointF(cx - r * 0.3f, cy - r * 0.3f));
        g.FillPath(&pg, &p);
        SolidBrush shine(Color(120, 255, 255, 255));
        g.FillEllipse(&shine, cx - r * 0.5f, cy - r * 0.5f, r * 0.5f, r * 0.35f);
    }

    FontFamily ff(L"Segoe UI");
    Font titleFont(&ff, 26.f, FontStyleBold, UnitPixel);
    Font subFont(&ff, 14.f, FontStyleRegular, UnitPixel);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter);

    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush gray(Color(255, 136, 136, 136));
    g.DrawString(L"Загрузка Mint DLC", -1, &titleFont, RectF(0, 256, (REAL)WIN_W, 40), &sf, &white);

    const wchar_t* sub = L"Подготовка…";
    static wchar_t buf[256];
    if (g_state.currentStep >= 0 && g_state.currentStep < 4) {
        const wchar_t* labels[] = {
            L"Проверка целостности файлов", L"Загрузка обновления ядра",
            L"Проверка подписки", L"Инъекция в Minecraft"
        };
        swprintf(buf, 256, L"%s…", labels[g_state.currentStep]);
        sub = buf;
    }
    g.DrawString(sub, -1, &subFont, RectF(0, 300, (REAL)WIN_W, 24), &sf, &gray);

    // Прогресс
    float bx = 56.f, by = 350.f, bw = WIN_W - 112.f, bh = 6.f;
    Font labelFont(&ff, 11.f, FontStyleBold, UnitPixel);
    Font pctFont(&ff, 22.f, FontStyleBold, UnitPixel);
    Font smallFont(&ff, 13.f, FontStyleRegular, UnitPixel);

    g.DrawString(L"ПРОГРЕСС", -1, &labelFont, PointF(bx, by - 30), &gray);

    wchar_t pct[16]; swprintf(pct, 16, L"%d", (int)g_state.progress);
    RectF psz; g.MeasureString(pct, -1, &pctFont, PointF(0, 0), &psz);
    g.DrawString(pct, -1, &pctFont, PointF(bx + bw - psz.Width - 18, by - 44), &white);
    g.DrawString(L"%", -1, &smallFont, PointF(bx + bw - 14, by - 30), &gray);

    SolidBrush trackBg(Color(255, 26, 26, 26));
    FillRounded(g, RectF(bx, by, bw, bh), bh / 2.f, trackBg);

    if (g_state.progress > 0.f) {
        float fw = bw * (g_state.progress / 100.f);
        if (fw < bh) fw = bh;
        LinearGradientBrush lg(PointF(bx, by), PointF(bx + fw, by),
            Color(255, 100, 100, 100), Color(255, 255, 255, 255));
        FillRounded(g, RectF(bx, by, fw, bh), bh / 2.f, lg);

        float gx = bx + fw - 8.f;
        GraphicsPath gp; gp.AddEllipse((REAL)(gx - 12), (REAL)(by - 6), (REAL)24, (REAL)(bh + 12));
        PathGradientBrush pg(&gp);
        pg.SetCenterColor(Color(180, 255, 255, 255));
        Color s[] = { Color(0, 255, 255, 255) }; int c = 1;
        pg.SetSurroundColors(s, &c);
        g.FillPath(&pg, &gp);
    }

    int totalMb = 128;
    wchar_t bytes[32];
    swprintf(bytes, 32, L"%d / %d МБ", (int)(g_state.progress / 100.f * totalMb), totalMb);
    RectF bsz; g.MeasureString(bytes, -1, &smallFont, PointF(0, 0), &bsz);
    g.DrawString(bytes, -1, &smallFont, PointF(bx + bw - bsz.Width, by + 16), &gray);

    // Шаги
    const wchar_t* labels[] = {
        L"Проверка целостности файлов", L"Загрузка обновления ядра",
        L"Проверка подписки", L"Инъекция в Minecraft"
    };
    Font stepFont(&ff, 13.f, FontStyleRegular, UnitPixel);
    Font statusFont(&ff, 10.f, FontStyleBold, UnitPixel);
    float sy = 420.f, sh = 44.f, gap = 8.f, sw = WIN_W - 112.f;
    for (int i = 0; i < 4; i++) {
        RectF r(bx, sy + i * (sh + gap), sw, sh);
        int st = g_state.stepState[i];
        if (st == 1) {
            SolidBrush activeBg(Color(255, 18, 18, 18));
            FillRounded(g, r, 10.f, activeBg);
            Pen activeBorder(Color(255, 26, 26, 26), 1.f);
            DrawRounded(g, r, 10.f, activeBorder);
        }
        float ix = r.X + 16.f, iy = r.Y + sh / 2.f, ir = 9.f;
        if (st == 2) {
            SolidBrush doneBg(Color(255, 255, 255, 255));
            g.FillEllipse(&doneBg, ix - ir, iy - ir, ir * 2, ir * 2);
            Pen check(Color(255, 0, 0, 0), 1.6f);
            check.SetStartCap(LineCapRound); check.SetEndCap(LineCapRound);
            g.DrawLine(&check, ix - 4, iy, ix - 1, iy + 3);
            g.DrawLine(&check, ix - 1, iy + 3, ix + 5, iy - 3);
        } else if (st == 1) {
            Pen ring(Color(255, 255, 255, 255), 1.4f);
            g.DrawEllipse(&ring, ix - ir, iy - ir, ir * 2, ir * 2);
            Pen arc(Color(255, 255, 255, 255), 1.8f);
            arc.SetStartCap(LineCapRound); arc.SetEndCap(LineCapRound);
            g.DrawArc(&arc, ix - ir, iy - ir, ir * 2, ir * 2, fmodf(t * 200.f, 360.f), 90.f);
        } else {
            Pen idle(Color(255, 26, 26, 26), 1.f);
            g.DrawEllipse(&idle, ix - ir, iy - ir, ir * 2, ir * 2);
        }
        SolidBrush txt(st == 0 ? Color(255, 136, 136, 136) : Color(255, 255, 255, 255));
        g.DrawString(labels[i], -1, &stepFont, PointF(r.X + 40, r.Y + 12), &txt);
        const wchar_t* stText = (st == 2) ? L"ГОТОВО" : (st == 1 ? L"…" : L"—");
        RectF ssz; g.MeasureString(stText, -1, &statusFont, PointF(0, 0), &ssz);
        SolidBrush stBrush(st == 2 ? Color(255, 255, 255, 255) : Color(255, 136, 136, 136));
        g.DrawString(stText, -1, &statusFont, PointF(r.X + sw - ssz.Width - 14, r.Y + 15), &stBrush);
    }

    // Кнопки внизу
    float by2 = WIN_H - 48 - 60 - 20;
    float halfW = (sw - 10.f) / 2.f;
    g_state.btnClose = RectF(bx, by2, halfW, 44.f);
    g_state.btnPlay = RectF(bx + halfW + 10.f, by2, halfW, 44.f);
    DrawButton(g, g_state.btnClose, L"Отменить", false, g_state.hoverClose, false);
    DrawButton(g, g_state.btnPlay, L"Запустить", true, g_state.hoverPlay, !g_state.done);

    // Футер
    Pen sep(Color(255, 26, 26, 26), 1.f);
    g.DrawLine(&sep, bx, WIN_H - 48 - 44, WIN_W - bx, WIN_H - 48 - 44);
    Font footFont(&ff, 12.f, FontStyleRegular, UnitPixel);
    g.DrawString(L"v2.0.0", -1, &footFont, PointF(bx, WIN_H - 48 - 32), &gray);
}

// ===================== ГЛАВНЫЙ ЭКРАН =====================
static void DrawMain(Graphics& g, float t) {
    DrawCard(g, t);
    DrawHeader(g, L"ГОТОВ");

    float cx = WIN_W / 2.f;
    FontFamily ff(L"Segoe UI");
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter);

    // Заголовок
    Font titleFont(&ff, 30.f, FontStyleBold, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush gray(Color(255, 136, 136, 136));
    g.DrawString(L"Mint DLC", -1, &titleFont, RectF(0, 110, (REAL)WIN_W, 44), &sf, &white);

    Font subFont(&ff, 14.f, FontStyleRegular, UnitPixel);
    g.DrawString(L"Готов к запуску", -1, &subFont, RectF(0, 150, (REAL)WIN_W, 24), &sf, &gray);

    // Центральная орб (статичная, чуть пульсирует)
    float cy = 250.f;
    float r = 50.f + 3.f * sinf(t * 1.5f);
    for (int i = 0; i < 2; i++) {
        float rr = r + 12.f + i * 12.f;
        Pen ring(Color((BYTE)(70 * (1.f - i * 0.5f)), 255, 255, 255), 1.f);
        g.DrawEllipse(&ring, cx - rr, cy - rr, rr * 2, rr * 2);
    }
    {
        GraphicsPath p; p.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(255, 255, 255, 255));
        Color s[] = { Color(255, 60, 60, 60), Color(255, 13, 13, 13) }; int c = 2;
        pg.SetSurroundColors(s, &c);
        pg.SetCenterPoint(PointF(cx - r * 0.3f, cy - r * 0.3f));
        g.FillPath(&pg, &p);
    }

    // Кнопки
    float bx = 56.f, bw = WIN_W - 112.f;
    g_state.btnPlay = RectF(bx, 360.f, bw, 54.f);
    g_state.btnAccount = RectF(bx, 428.f, bw, 44.f);
    DrawButton(g, g_state.btnPlay, L"▶  Играть", true, g_state.hoverPlay, !g_state.subscribed);
    DrawButton(g, g_state.btnAccount, L"Личный кабинет", false, g_state.hoverAccount, false);

    // Подсказка
    Font smallFont(&ff, 12.f, FontStyleRegular, UnitPixel);
    if (g_state.subscribed) {
        wchar_t hint[128];
        swprintf(hint, 128, L"Подписка: %s · до %s", g_state.userPlan.c_str(), g_state.userExpires.c_str());
        g.DrawString(hint, -1, &smallFont, RectF(0, 492, (REAL)WIN_W, 20), &sf, &gray);
    } else {
        SolidBrush red(Color(255, 255, 102, 102));
        g.DrawString(L"Подписка не активна — оформите тариф", -1, &smallFont,
            RectF(0, 492, (REAL)WIN_W, 20), &sf, &red);
    }

    // Футер
    Pen sep(Color(255, 26, 26, 26), 1.f);
    g.DrawLine(&sep, bx, WIN_H - 48 - 44, WIN_W - bx, WIN_H - 48 - 44);
    Font footFont(&ff, 12.f, FontStyleRegular, UnitPixel);
    g.DrawString(L"v2.0.0", -1, &footFont, PointF(bx, WIN_H - 48 - 32), &gray);
}

// ===================== ЛИЧНЫЙ КАБИНЕТ =====================
static void DrawAccount(Graphics& g, float t) {
    DrawCard(g, t);
    DrawHeader(g, L"АККАУНТ");

    float bx = 56.f, bw = WIN_W - 112.f;
    FontFamily ff(L"Segoe UI");
    Font titleFont(&ff, 26.f, FontStyleBold, UnitPixel);
    Font labelFont(&ff, 11.f, FontStyleBold, UnitPixel);
    Font valueFont(&ff, 16.f, FontStyleBold, UnitPixel);
    Font smallFont(&ff, 12.f, FontStyleRegular, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush gray(Color(255, 136, 136, 136));

    g.DrawString(L"Личный кабинет", -1, &titleFont, PointF(bx, 100), &white);

    // Карточка профиля
    RectF profile(bx, 150.f, bw, 110.f);
    SolidBrush cardBg(Color(255, 18, 18, 18));
    FillRounded(g, profile, 16.f, cardBg);
    Pen cardBorder(Color(255, 26, 26, 26), 1.f);
    DrawRounded(g, profile, 16.f, cardBorder);

    // Аватар-кружок
    float ax = profile.X + 48.f, ay = profile.Y + 55.f, ar = 26.f;
    SolidBrush avBg(Color(255, 255, 255, 255));
    g.FillEllipse(&avBg, ax - ar, ay - ar, ar * 2, ar * 2);
    Font avFont(&ff, 22.f, FontStyleBold, UnitPixel);
    SolidBrush avTxt(Color(255, 0, 0, 0));
    StringFormat csf; csf.SetAlignment(StringAlignmentCenter); csf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(L"P", -1, &avFont, RectF(ax - ar, ay - ar, ar * 2, ar * 2), &csf, &avTxt);

    // Имя + email
    g.DrawString(g_state.userName.c_str(), -1, &valueFont, PointF(profile.X + 92, profile.Y + 26), &white);
    g.DrawString(g_state.userEmail.c_str(), -1, &smallFont, PointF(profile.X + 92, profile.Y + 50), &gray);

    // Статус подписки
    g.DrawString(L"ПОДПИСКА", -1, &labelFont, PointF(bx, 286), &gray);
    RectF subBox(bx, 304.f, bw, 90.f);
    SolidBrush subBg(Color(255, 18, 18, 18));
    FillRounded(g, subBox, 16.f, subBg);
    DrawRounded(g, subBox, 16.f, cardBorder);

    if (g_state.subscribed) {
        SolidBrush planTxt(Color(255, 255, 255, 255));
        g.DrawString(g_state.userPlan.c_str(), -1, &valueFont, PointF(subBox.X + 20, subBox.Y + 18), &planTxt);
        wchar_t exp[128];
        swprintf(exp, 128, L"Активна до %s", g_state.userExpires.c_str());
        g.DrawString(exp, -1, &smallFont, PointF(subBox.X + 20, subBox.Y + 44), &gray);

        // Плашка "АКТИВНА"
        RectF pill(subBox.X + subBox.Width - 110, subBox.Y + 16, 90.f, 24.f);
        SolidBrush pillBg(Color(255, 255, 255, 255));
        FillRounded(g, pill, 12.f, pillBg);
        Font pillFont(&ff, 10.f, FontStyleBold, UnitPixel);
        SolidBrush pillTxt(Color(255, 0, 0, 0));
        StringFormat psf; psf.SetAlignment(StringAlignmentCenter); psf.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"АКТИВНА", -1, &pillFont, pill, &psf, &pillTxt);
    } else {
        SolidBrush red(Color(255, 255, 102, 102));
        g.DrawString(L"Нет активной подписки", -1, &valueFont, PointF(subBox.X + 20, subBox.Y + 20), &red);
        g.DrawString(L"Оформите тариф на сайте", -1, &smallFont, PointF(subBox.X + 20, subBox.Y + 48), &gray);
    }

    // Кнопки
    g_state.btnBack = RectF(bx, 420.f, bw, 44.f);
    g_state.btnLogout = RectF(bx, 480.f, bw, 44.f);
    DrawButton(g, g_state.btnBack, L"← Назад", false, g_state.hoverBack, false);
    DrawButton(g, g_state.btnLogout, L"Выйти из аккаунта", false, g_state.hoverLogout, false);

    // Футер
    Pen sep(Color(255, 26, 26, 26), 1.f);
    g.DrawLine(&sep, bx, WIN_H - 48 - 44, WIN_W - bx, WIN_H - 48 - 44);
    Font footFont(&ff, 12.f, FontStyleRegular, UnitPixel);
    g.DrawString(L"v2.0.0", -1, &footFont, PointF(bx, WIN_H - 48 - 32), &gray);
}

// ===================== ЛОГИКА =====================
static void UpdateLogic(float dt) {
    if (g_state.screen != Screen::Loading) return;
    if (!g_state.running || g_state.done || g_state.cancelled) return;

    g_state.stepTimer += dt;
    if (g_state.currentStep < 0) {
        g_state.currentStep = 0;
        g_state.stepState[0] = 1;
        g_state.stepTimer = 0.f;
    }
    int idx = g_state.currentStep;
    float weights[] = { 15.f, 55.f, 15.f, 15.f };
    if (idx >= 4) { g_state.done = true; g_state.running = false; g_state.progress = 100.f; return; }

    float sumBefore = 0.f;
    for (int i = 0; i < idx; i++) sumBefore += weights[i];
    float dur = 1.0f + weights[idx] * 0.02f;
    float k = g_state.stepTimer / dur;
    if (k > 1.f) k = 1.f;
    float e = 1.f - powf(1.f - k, 3.f);
    g_state.progress = sumBefore + weights[idx] * e;

    if (k >= 1.f) {
        g_state.stepState[idx] = 2;
        g_state.currentStep++;
        g_state.stepTimer = 0.f;
        if (g_state.currentStep < 4) g_state.stepState[g_state.currentStep] = 1;
        else { g_state.done = true; g_state.running = false; g_state.progress = 100.f; }
    }
}

// ===================== ОКНО =====================
class LauncherWindow {
public:
    LauncherWindow() {
        WNDCLASSEX wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        wc.lpszClassName = L"MintDLCLauncherClass";
        RegisterClassEx(&wc);

        DWORD style = WS_POPUP | WS_VISIBLE;
        DWORD exStyle = WS_EX_COMPOSITED | WS_EX_LAYERED;
        hwnd = CreateWindowEx(exStyle, wc.lpszClassName, WIN_TITLE, style,
            0, 0, WIN_W, WIN_H, nullptr, nullptr, wc.hInstance, this);

        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(hwnd, nullptr, (sw - WIN_W) / 2, (sh - WIN_H) / 2, 0, 0,
            SWP_NOSIZE | SWP_NOZORDER);

        // Двойная буферизация через память
        hdcScreen = GetDC(hwnd);
        hdcMem = CreateCompatibleDC(hdcScreen);
        bmpMem = CreateCompatibleBitmap(hdcScreen, WIN_W, WIN_H);
        oldBmp = (HBITMAP)SelectObject(hdcMem, bmpMem);

        SetTimer(hwnd, 1, 16, nullptr); // ~60 FPS

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }

    ~LauncherWindow() {
        if (hwnd) DestroyWindow(hwnd);
        if (oldBmp) SelectObject(hdcMem, oldBmp);
        if (bmpMem) DeleteObject(bmpMem);
        if (hdcMem) DeleteDC(hdcMem);
        if (hdcScreen) ReleaseDC(hwnd, hdcScreen);
    }

    int Run() {
        MSG msg;
        ULONGLONG last = nowMs();
        while (GetMessage(&msg, nullptr, 0, 0)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            ULONGLONG now = nowMs();
            float dt = (now - last) / 1000.f;
            if (dt > 0.1f) dt = 0.1f;
            last = now;
            UpdateLogic(dt);
        }
        return (int)msg.wParam;
    }

private:
    HWND hwnd = nullptr;
    HDC hdcScreen = nullptr, hdcMem = nullptr;
    HBITMAP bmpMem = nullptr, oldBmp = nullptr;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        LauncherWindow* self = nullptr;
        if (msg == WM_CREATE) {
            CREATESTRUCT* cs = (CREATESTRUCT*)lp;
            self = (LauncherWindow*)cs->lpCreateParams;
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        } else {
            self = (LauncherWindow*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        }

        switch (msg) {
        case WM_TIMER: {
            if (self && self->hwnd) InvalidateRect(self->hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self && self->hdcMem) {
                // Рисуем в память
                {
                    Graphics g(self->hdcMem);
                    g.SetSmoothingMode(SmoothingModeAntiAlias);
                    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                    float t = (float)(nowMs() / 1000.0);
                    DrawBackground(g, t);
                    switch (g_state.screen) {
                    case Screen::Loading: DrawLoading(g, t); break;
                    case Screen::Main:    DrawMain(g, t); break;
                    case Screen::Account: DrawAccount(g, t); break;
                    }
                }
                // Копируем на экран одним куском
                BitBlt(hdc, 0, 0, WIN_W, WIN_H, self->hdcMem, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (self) {
                int x = LOWORD(lp), y = HIWORD(lp);
                self->OnMouseMove(x, y);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (self) self->OnClick(LOWORD(lp), HIWORD(lp));
            return 0;
        }
        case WM_KEYDOWN: {
            if (wp == VK_ESCAPE) PostQuitMessage(0);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProc(hwnd, msg, wp, lp);
    }

    void OnMouseMove(int x, int y) {
        g_state.hoverPlay = Hit(g_state.btnPlay, x, y);
        g_state.hoverAccount = Hit(g_state.btnAccount, x, y);
        g_state.hoverClose = Hit(g_state.btnClose, x, y);
        g_state.hoverBack = Hit(g_state.btnBack, x, y);
        g_state.hoverLogout = Hit(g_state.btnLogout, x, y);
    }

    void OnClick(int x, int y) {
        if (g_state.screen == Screen::Loading) {
            if (Hit(g_state.btnClose, x, y)) {
                g_state.cancelled = true;
                g_state.running = false;
                PostQuitMessage(0);
                return;
            }
            if (Hit(g_state.btnPlay, x, y) && g_state.done) {
                g_state.screen = Screen::Main;
                return;
            }
        } else if (g_state.screen == Screen::Main) {
            if (Hit(g_state.btnPlay, x, y)) {
                if (!g_state.subscribed) {
                    MessageBoxW(hwnd, L"Нет активной подписки.\nОформите тариф на сайте.", L"Mint DLC", MB_OK | MB_ICONWARNING);
                } else {
                    MessageBoxW(hwnd, L"Запуск Minecraft...\n(Добавьте вызов java/инжектора)", L"Mint DLC", MB_OK | MB_ICONINFORMATION);
                }
                return;
            }
            if (Hit(g_state.btnAccount, x, y)) {
                g_state.screen = Screen::Account;
                return;
            }
        } else if (g_state.screen == Screen::Account) {
            if (Hit(g_state.btnBack, x, y)) {
                g_state.screen = Screen::Main;
                return;
            }
            if (Hit(g_state.btnLogout, x, y)) {
                g_state.userName = L"Гость";
                g_state.userEmail = L"—";
                g_state.userPlan = L"Нет";
                g_state.userExpires = L"—";
                g_state.subscribed = false;
                g_state.screen = Screen::Main;
                return;
            }
        }
    }
};

// ===================== ТОЧКА ВХОДА =====================
int APIENTRY wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken;
    GdiplusStartup(&gdiToken, &gdiInput, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int result = 0;
    {
        LauncherWindow win;
        result = win.Run();
    }

    CoUninitialize();
    GdiplusShutdown(gdiToken);
    return result;
}
