// Mint DLC Launcher — native Win32 + GDI+
// Build (MinGW):  g++ -O2 -mwindows launcher.cpp -o MintDLC-Launcher.exe -lgdiplus -luser32 -lgdi32 -lole32 -static
// Build (MSVC):   cl /O2 /EHsc launcher.cpp /link gdiplus.lib user32.lib gdi32.lib ole32.lib

#define UNICODE
#define _UNICODE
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

// ===================== НАСТРОЙКИ =====================
static const int   WIN_W = 480;
static const int   WIN_H = 720;
static const wchar_t* WIN_TITLE = L"Mint DLC Launcher";

// Шаги загрузки
struct Step {
    const wchar_t* label;
    const wchar_t* stage;
    float weight;   // доля от 100
};
static std::vector<Step> g_steps = {
    { L"Проверка целостности файлов", L"Проверка файлов", 15.f },
    { L"Загрузка обновления ядра",    L"Загрузка ядра",   55.f },
    { L"Проверка подписки",           L"Проверка подписки",15.f },
    { L"Инъекция в Minecraft",        L"Инъекция",         15.f }
};

// ===================== ГЛОБАЛЬНОЕ СОСТОЯНИЕ =====================
struct AppState {
    float progress = 0.f;          // 0..100
    int   currentStep = -1;
    std::vector<int> stepState;    // 0 idle, 1 active, 2 done
    bool  running = true;
    bool  done = false;
    bool  cancelled = false;
    ULONGLONG startTick = 0;
    float  stepTimer = 0.f;

    AppState() { stepState.assign(g_steps.size(), 0); }
};
static AppState g_state;

static ULONGLONG nowMs() { return GetTickCount64(); }

// ===================== УТИЛИТЫ GDI+ =====================
static Color C(BYTE a, BYTE r, BYTE g, BYTE b) { return Color(a, r, g, b); }

static void AddRoundedRect(GraphicsPath& path, RectF r, float rad) {
    float d = rad * 2.f;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

static void FillRounded(Graphics& g, RectF r, float rad, Brush& b) {
    GraphicsPath p;
    AddRoundedRect(p, r, rad);
    g.FillPath(&b, &p);
}
static void DrawRounded(Graphics& g, RectF r, float rad, Pen& pen) {
    GraphicsPath p;
    AddRoundedRect(p, r, rad);
    g.DrawPath(&pen, &p);
}

// ===================== ОТРИСОВКА ФОНА =====================
static void DrawBackground(Graphics& g, float t) {
    // Чёрный фон
    SolidBrush bg(Color(255, 0, 0, 0));
    g.FillRectangle(&bg, 0, 0, WIN_W, WIN_H);

    // Aurora-блобы (плавно двигаются)
    {
        float ox = sinf(t * 0.15f) * 40.f;
        float oy = cosf(t * 0.12f) * 30.f;

        // Верхний левый
        {
            GraphicsPath p;
            p.AddEllipse(20.f + ox, 20.f + oy, 320.f, 220.f);
            PathGradientBrush pg(&p);
            pg.SetCenterColor(Color(28, 255, 255, 255));
            Color surround[] = { Color(0, 255, 255, 255) };
            int cnt = 1;
            pg.SetSurroundColors(surround, &cnt);
            g.FillPath(&pg, &p);
        }
        // Правый нижний
        {
            GraphicsPath p;
            p.AddEllipse(WIN_W - 340.f - ox, WIN_H - 300.f - oy, 340.f, 260.f);
            PathGradientBrush pg(&p);
            pg.SetCenterColor(Color(20, 255, 255, 255));
            Color surround[] = { Color(0, 255, 255, 255) };
            int cnt = 1;
            pg.SetSurroundColors(surround, &cnt);
            g.FillPath(&pg, &p);
        }
    }

    // Сетка (80px) с радиальной маской
    {
        Pen grid(Color(8, 255, 255, 255), 1.f);
        for (int x = 0; x < WIN_W; x += 80)
            g.DrawLine(&grid, x, 0, x, WIN_H);
        for (int y = 0; y < WIN_H; y += 80)
            g.DrawLine(&grid, 0, y, WIN_W, y);

        // Маска: заливаем края чёрным радиально (упрощённо — 4 градиента)
        // Достаточно лёгкого затемнения по краям:
        GraphicsPath p;
        p.AddRectangle(RectF(-100, -100, WIN_W + 200, WIN_H + 200));
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(0, 0, 0, 0));
        Color surround[] = { Color(200, 0, 0, 0) };
        int cnt = 1;
        pg.SetSurroundColors(surround, &cnt);
        // Центр маски — центр окна
        pg.SetCenterPoint(PointF(WIN_W / 2.f, WIN_H / 2.f));
        g.FillPath(&pg, &p);
    }
}

// ===================== ОТРИСОВКА UI =====================
static void DrawUI(Graphics& g, float t) {
    // === Карточка ===
    RectF card(24, 24, WIN_W - 48, WIN_H - 48);
    {
        SolidBrush cardBg(Color(255, 13, 13, 13));
        FillRounded(g, card, 24.f, cardBg);

        // Светящаяся рамка (пульсирует)
        BYTE a = (BYTE)(40 + 40 * (0.5f + 0.5f * sinf(t * 1.2f)));
        Pen border(Color(a, 255, 255, 255), 1.f);
        DrawRounded(g, card, 24.f, border);

        Pen inner(Color(255, 26, 26, 26), 1.f);
        DrawRounded(g, RectF(card.X + 1, card.Y + 1, card.Width - 2, card.Height - 2), 23.f, inner);
    }

    // === Шапка: логотип + бейдж ===
    {
        FontFamily ff(L"Segoe UI");
        Font logoFont(&ff, 22.f, FontStyleBold, UnitPixel);

        // "MINT" белым, "DLC" серым
        SolidBrush white(Color(255, 255, 255, 255));
        SolidBrush gray(Color(255, 136, 136, 136));
        g.DrawString(L"MINT", -1, &logoFont, PointF(56, 44), &white);
        RectF sz;
        g.MeasureString(L"MINT", -1, &logoFont, PointF(0, 0), &sz);
        g.DrawString(L"DLC", -1, &logoFont, PointF(56 + sz.Width - 2, 44), &gray);

        // Бейдж "Подключено"
        Font badgeFont(&ff, 11.f, FontStyleBold, UnitPixel);
        RectF badgeRect(WIN_W - 56 - 130, 46, 130, 28);
        SolidBrush badgeBg(Color(255, 20, 20, 20));
        FillRounded(g, badgeRect, 14.f, badgeBg);
        Pen badgeBorder(Color(255, 26, 26, 26), 1.f);
        DrawRounded(g, badgeRect, 14.f, badgeBorder);

        // Точка с пульсацией
        float pulse = 0.5f + 0.5f * sinf(t * 2.5f);
        SolidBrush dot(Color(255, 255, 255, 255));
        g.FillEllipse(&dot, badgeRect.X + 12, badgeRect.Y + 11, 6, 6);
        Pen dotRing(Color((BYTE)(120 * (1.f - pulse)), 255, 255, 255), 1.f);
        float ringR = 3.f + pulse * 4.f;
        g.DrawEllipse(&dotRing, badgeRect.X + 15 - ringR, badgeRect.Y + 14 - ringR, ringR * 2, ringR * 2);

        SolidBrush badgeTxt(Color(255, 136, 136, 136));
        g.DrawString(L"ПОДКЛЮЧЕНО", -1, &badgeFont, PointF(badgeRect.X + 24, badgeRect.Y + 7), &badgeTxt);
    }

    // === Центральная орб ===
    {
        float cx = WIN_W / 2.f;
        float cy = 190.f;
        float r  = 42.f + 3.f * sinf(t * 1.5f);

        // Внешние кольца
        for (int i = 0; i < 2; i++) {
            float rr = r + 10.f + i * 10.f;
            BYTE a = (BYTE)(60 * (1.f - i * 0.5f));
            Pen ring(Color(a, 255, 255, 255), 1.f);
            g.DrawEllipse(&ring, cx - rr, cy - rr, rr * 2, rr * 2);
        }

        // Сама сфера (радиальный градиент)
        GraphicsPath p;
        p.AddEllipse(cx - r, cy - r, r * 2, r * 2);
        PathGradientBrush pg(&p);
        pg.SetCenterColor(Color(255, 255, 255, 255));
        Color surround[] = { Color(255, 60, 60, 60), Color(255, 13, 13, 13) };
        int cnt = 2;
        pg.SetSurroundColors(surround, &cnt);
        pg.SetCenterPoint(PointF(cx - r * 0.3f, cy - r * 0.3f));
        g.FillPath(&pg, &p);

        // Блик
        SolidBrush shine(Color(120, 255, 255, 255));
        g.FillEllipse(&shine, cx - r * 0.5f, cy - r * 0.5f, r * 0.5f, r * 0.35f);
    }

    // === Заголовок статуса ===
    {
        FontFamily ff(L"Segoe UI");
        Font titleFont(&ff, 26.f, FontStyleBold, UnitPixel);
        Font subFont(&ff, 14.f, FontStyleRegular, UnitPixel);

        // "Загрузка Mint DLC" — белый с лёгким свечением
        StringFormat sf;
        sf.SetAlignment(StringAlignmentCenter);
        RectF titleRect(0, 256, (REAL)WIN_W, 40);
        SolidBrush white(Color(255, 255, 255, 255));
        g.DrawString(L"Загрузка Mint DLC", -1, &titleFont, titleRect, &sf, &white);

        // Подзаголовок — текущий шаг
        const wchar_t* sub = L"Подготовка лаунчера…";
        if (g_state.currentStep >= 0 && g_state.currentStep < (int)g_steps.size()) {
            static wchar_t buf[256];
            swprintf(buf, 256, L"%s…", g_steps[g_state.currentStep].label);
            sub = buf;
        }
        if (g_state.done) sub = L"Нажмите «Запустить»";

        RectF subRect(0, 300, (REAL)WIN_W, 24);
        SolidBrush gray(Color(255, 136, 136, 136));
        g.DrawString(sub, -1, &subFont, subRect, &sf, &gray);
    }

    // === Прогресс-бар ===
    {
        float bx = 56.f;
        float by = 350.f;
        float bw = WIN_W - 112.f;
        float bh = 6.f;

        // Подписи сверху
        FontFamily ff(L"Segoe UI");
        Font labelFont(&ff, 11.f, FontStyleBold, UnitPixel);
        Font pctFont(&ff, 22.f, FontStyleBold, UnitPixel);
        Font smallFont(&ff, 13.f, FontStyleRegular, UnitPixel);

        SolidBrush gray(Color(255, 136, 136, 136));
        SolidBrush white(Color(255, 255, 255, 255));

        g.DrawString(L"ПРОГРЕСС", -1, &labelFont, PointF(bx, by - 30), &gray);

        wchar_t pct[16];
        swprintf(pct, 16, L"%d", (int)g_state.progress);
        RectF pctSz;
        g.MeasureString(pct, -1, &pctFont, PointF(0, 0), &pctSz);
        g.DrawString(pct, -1, &pctFont, PointF(bx + bw - pctSz.Width - 18, by - 44), &white);
        g.DrawString(L"%", -1, &smallFont, PointF(bx + bw - 14, by - 30), &gray);

        // Трек
        RectF track(bx, by, bw, bh);
        SolidBrush trackBg(Color(255, 26, 26, 26));
        FillRounded(g, track, bh / 2.f, trackBg);

        // Заполнение
        if (g_state.progress > 0.f) {
            float fw = bw * (g_state.progress / 100.f);
            if (fw < bh) fw = bh;
            RectF fill(bx, by, fw, bh);

            LinearGradientBrush lg(
                PointF(bx, by), PointF(bx + fw, by),
                Color(255, 100, 100, 100), Color(255, 255, 255, 255));
            lg.SetWrapMode(WrapModeTileFlipX);
            FillRounded(g, fill, bh / 2.f, &lg);

            // Свечение на конце
            float gx = bx + fw - 8.f;
            GraphicsPath gp;
            gp.AddEllipse(gx - 12, by - 6, 24, bh + 12);
            PathGradientBrush pg(&gp);
            pg.SetCenterColor(Color(180, 255, 255, 255));
            Color surround[] = { Color(0, 255, 255, 255) };
            int cnt = 1;
            pg.SetSurroundColors(surround, &cnt);
            g.FillPath(&pg, &gp);
        }

        // Мета: стадия и байты
        const wchar_t* stage = L"Ожидание";
        if (g_state.currentStep >= 0 && g_state.currentStep < (int)g_steps.size())
            stage = g_steps[g_state.currentStep].stage;
        if (g_state.done) stage = L"Готово";

        g.DrawString(stage, -1, &smallFont, PointF(bx, by + 16), &gray);

        int totalMb = 128;
        int doneMb = (int)(g_state.progress / 100.f * totalMb);
        wchar_t bytes[32];
        swprintf(bytes, 32, L"%d / %d МБ", doneMb, totalMb);
        RectF bytesSz;
        g.MeasureString(bytes, -1, &smallFont, PointF(0, 0), &bytesSz);
        g.DrawString(bytes, -1, &smallFont, PointF(bx + bw - bytesSz.Width, by + 16), &gray);
    }

    // === Список шагов ===
    {
        float sx = 56.f;
        float sy = 420.f;
        float sw = WIN_W - 112.f;
        float sh = 44.f;
        float gap = 8.f;

        FontFamily ff(L"Segoe UI");
        Font stepFont(&ff, 13.f, FontStyleRegular, UnitPixel);
        Font statusFont(&ff, 10.f, FontStyleBold, UnitPixel);

        for (size_t i = 0; i < g_steps.size(); i++) {
            RectF r(sx, sy + i * (sh + gap), sw, sh);
            int st = g_state.stepState[i];

            if (st == 1) {
                SolidBrush activeBg(Color(255, 18, 18, 18));
                FillRounded(g, r, 10.f, activeBg);
                Pen activeBorder(Color(255, 26, 26, 26), 1.f);
                DrawRounded(g, r, 10.f, activeBorder);
            }

            // Иконка-кружок
            float ix = r.X + 16.f;
            float iy = r.Y + sh / 2.f;
            float ir = 9.f;

            if (st == 2) {
                SolidBrush doneBg(Color(255, 255, 255, 255));
                g.FillEllipse(&doneBg, ix - ir, iy - ir, ir * 2, ir * 2);
                Pen check(Color(255, 0, 0, 0), 1.6f);
                check.SetStartCap(LineCapRound);
                check.SetEndCap(LineCapRound);
                g.DrawLine(&check, ix - 4, iy, ix - 1, iy + 3);
                g.DrawLine(&check, ix - 1, iy + 3, ix + 5, iy - 3);
            } else if (st == 1) {
                Pen ring(Color(255, 255, 255, 255), 1.4f);
                g.DrawEllipse(&ring, ix - ir, iy - ir, ir * 2, ir * 2);
                // Вращающаяся дуга
                float a0 = fmodf(t * 200.f, 360.f);
                Pen arc(Color(255, 255, 255, 255), 1.8f);
                arc.SetStartCap(LineCapRound);
                arc.SetEndCap(LineCapRound);
                g.DrawArc(&arc, ix - ir, iy - ir, ir * 2, ir * 2, a0, 90.f);
            } else {
                Pen idle(Color(255, 26, 26, 26), 1.f);
                g.DrawEllipse(&idle, ix - ir, iy - ir, ir * 2, ir * 2);
            }

            // Текст
            Color txtCol = (st == 0) ? Color(255, 136, 136, 136) : Color(255, 255, 255, 255);
            SolidBrush txtBrush(txtCol);
            g.DrawString(g_steps[i].label, -1, &stepFont, PointF(r.X + 40, r.Y + 12), &txtBrush);

            // Статус справа
            const wchar_t* stText = (st == 2) ? L"ГОТОВО" : (st == 1 ? L"…" : L"—");
            Color stCol = (st == 2) ? Color(255, 255, 255, 255) : Color(255, 136, 136, 136);
            SolidBrush stBrush(stCol);
            RectF stSz;
            g.MeasureString(stText, -1, &statusFont, PointF(0, 0), &stSz);
            g.DrawString(stText, -1, &statusFont,
                PointF(r.X + sw - stSz.Width - 14, r.Y + 15), &stBrush);
        }
    }

    // === Кнопки ===
    {
        float by = WIN_H - 48 - 60 - 20; // над футером
        float bx = 56.f;
        float bw = WIN_W - 112.f;
        float bh = 44.f;
        float gap = 10.f;
        float halfW = (bw - gap) / 2.f;

        FontFamily ff(L"Segoe UI");
        Font btnFont(&ff, 14.f, FontStyleBold, UnitPixel);

        // "Отменить" — outline
        RectF r1(bx, by, halfW, bh);
        {
            SolidBrush bg(Color(255, 13, 13, 13));
            FillRounded(g, r1, bh / 2.f, bg);
            Pen border(Color(255, 51, 51, 51), 1.f);
            DrawRounded(g, r1, bh / 2.f, border);

            SolidBrush txt(Color(255, 255, 255, 255));
            StringFormat sf;
            sf.SetAlignment(StringAlignmentCenter);
            sf.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(L"Отменить", -1, &btnFont, r1, &sf, &txt);
        }

        // "Запустить" — primary (белая) или disabled
        RectF r2(bx + halfW + gap, by, halfW, bh);
        {
            bool enabled = g_state.done && !g_state.cancelled;
            if (enabled) {
                SolidBrush bg(Color(255, 255, 255, 255));
                FillRounded(g, r2, bh / 2.f, bg);
                SolidBrush txt(Color(255, 0, 0, 0));
                StringFormat sf;
                sf.SetAlignment(StringAlignmentCenter);
                sf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(L"Запустить", -1, &btnFont, r2, &sf, &txt);
            } else {
                SolidBrush bg(Color(255, 20, 20, 20));
                FillRounded(g, r2, bh / 2.f, bg);
                Pen border(Color(255, 26, 26, 26), 1.f);
                DrawRounded(g, r2, bh / 2.f, border);
                SolidBrush txt(Color(120, 136, 136, 136));
                StringFormat sf;
                sf.SetAlignment(StringAlignmentCenter);
                sf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(L"Запустить", -1, &btnFont, r2, &sf, &txt);
            }
        }
    }

    // === Футер ===
    {
        FontFamily ff(L"Segoe UI");
        Font footFont(&ff, 12.f, FontStyleRegular, UnitPixel);
        SolidBrush gray(Color(255, 136, 136, 136));

        // Разделитель
        Pen sep(Color(255, 26, 26, 26), 1.f);
        g.DrawLine(&sep, 56, WIN_H - 48 - 44, WIN_W - 56, WIN_H - 48 - 44);

        g.DrawString(L"v1.0.0", -1, &footFont, PointF(56, WIN_H - 48 - 32), &gray);

        const wchar_t* right = L"Discord";
        RectF sz;
        g.MeasureString(right, -1, &footFont, PointF(0, 0), &sz);
        g.DrawString(right, -1, &footFont,
            PointF(WIN_W - 56 - sz.Width, WIN_H - 48 - 32), &gray);
    }
}

// ===================== ОБНОВЛЕНИЕ ЛОГИКИ =====================
static void UpdateLogic(float dt) {
    if (!g_state.running || g_state.done || g_state.cancelled) return;

    g_state.stepTimer += dt;

    if (g_state.currentStep < 0) {
        // Начинаем первый шаг
        g_state.currentStep = 0;
        g_state.stepState[0] = 1;
        g_state.stepTimer = 0.f;
    }

    int idx = g_state.currentStep;
    if (idx >= (int)g_steps.size()) {
        g_state.done = true;
        g_state.running = false;
        g_state.progress = 100.f;
        return;
    }

    // Целевой прогресс текущего шага
    float sumBefore = 0.f;
    for (int i = 0; i < idx; i++) sumBefore += g_steps[i].weight;
    float target = sumBefore + g_steps[idx].weight;

    // Длительность шага ~ 1.2–1.8 сек
    float dur = 1.0f + g_steps[idx].weight * 0.02f;
    float k = g_state.stepTimer / dur;
    if (k > 1.f) k = 1.f;
    // EaseOutCubic
    float e = 1.f - powf(1.f - k, 3.f);
    g_state.progress = sumBefore + g_steps[idx].weight * e;

    if (k >= 1.f) {
        g_state.stepState[idx] = 2;
        g_state.currentStep++;
        g_state.stepTimer = 0.f;
        if (g_state.currentStep < (int)g_steps.size()) {
            g_state.stepState[g_state.currentStep] = 1;
        } else {
            g_state.done = true;
            g_state.running = false;
            g_state.progress = 100.f;
        }
    }
}

// ===================== КЛАСС ОКНА =====================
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
        hwnd = CreateWindowEx(0, wc.lpszClassName, WIN_TITLE, style,
            0, 0, WIN_W, WIN_H, nullptr, nullptr, wc.hInstance, this);

        // Центрируем
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(hwnd, nullptr, (sw - WIN_W) / 2, (sh - WIN_H) / 2, 0, 0,
            SWP_NOSIZE | SWP_NOZORDER);

        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }

    ~LauncherWindow() {
        if (hwnd) DestroyWindow(hwnd);
    }

    int Run() {
        MSG msg;
        ULONGLONG last = nowMs();
        while (GetMessage(&msg, nullptr, 0, 0)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessage(&msg);

            // Обновление логики и перерисовка
            ULONGLONG now = nowMs();
            float dt = (now - last) / 1000.f;
            if (dt > 0.1f) dt = 0.1f;
            last = now;

            if (hwnd && IsWindow(hwnd)) {
                UpdateLogic(dt);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return (int)msg.wParam;
    }

private:
    HWND hwnd = nullptr;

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
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            {
                Graphics g(hdc);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

                float t = (float)(nowMs() / 1000.0);
                DrawBackground(g, t);
                DrawUI(g, t);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            int x = LOWORD(lp);
            int y = HIWORD(lp);
            if (self) self->OnClick(x, y);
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

    void OnClick(int x, int y) {
        // Кнопки внизу
        float by = WIN_H - 48 - 60 - 20;
        float bx = 56.f;
        float bw = WIN_W - 112.f;
        float bh = 44.f;
        float gap = 10.f;
        float halfW = (bw - gap) / 2.f;

        RectF r1(bx, by, halfW, bh);
        RectF r2(bx + halfW + gap, by, halfW, bh);

        if (x >= r1.X && x <= r1.X + r1.Width && y >= r1.Y && y <= r1.Y + r1.Height) {
            // Отменить
            g_state.cancelled = true;
            g_state.running = false;
            return;
        }
        if (x >= r2.X && x <= r2.X + r2.Width && y >= r2.Y && y <= r2.Y + r2.Height) {
            if (g_state.done && !g_state.cancelled) {
                // TODO: здесь запуск Minecraft / инъекция
                MessageBoxW(hwnd, L"Здесь будет запуск Minecraft.\nДобавьте вызов java/инжектора.", L"Mint DLC", MB_OK | MB_ICONINFORMATION);
            }
            return;
        }
    }
};

// ===================== ТОЧКА ВХОДА =====================
int APIENTRY wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    // Инициализация GDI+
    GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken;
    GdiplusStartup(&gdiToken, &gdiInput, nullptr);

    // Инициализация COM (для будущего)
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