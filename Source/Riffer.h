// Riffer: string-roll editor opened by right-clicking the GUITAR tab
struct Riffer : Component, Timer
{
    Arp& a; std::function<void()> onPlay;
    static constexpr int LEFT = 90, TOP = 112, LANE = 30, AUTO = 140;
    enum { SELECT, MUTE, PEN, ERASE, CUT, GLUE };
    int tool = PEN, autoType = 2, cur = -1, dragMode = 0; double scroll = 0, ppq = 70, grab = 0;
    TextButton tools[6], acts[7], autos[5];   // acts: undo copy paste dup clear play close
    ComboBox kind, legato, snap, bars;
    std::vector<std::vector<RiffNote>> undo; std::vector<RiffNote> clip;
    Riffer(Arp& p) : a(p)
    {
        const char* t[] = { "Select", "Mute", "Pencil", "Eraser", "Scissors", "Glue" }, *c[] = { "Undo", "Copy", "Paste", "Duplicate", "Clear", "Play", "Close" }, *u[] = { "Bend", "1.Mod", "Velocity", "64.Hold", "7.Volume" };
        for (int i = 0; i < 6; ++i) { addAndMakeVisible(tools[i]); tools[i].setButtonText(t[i]); tools[i].onClick = [this, i] { tool = i; refresh(); }; }
        for (int i = 0; i < 7; ++i) { addAndMakeVisible(acts[i]); acts[i].setButtonText(c[i]); acts[i].onClick = [this, i] { act(i); }; }
        for (int i = 0; i < 5; ++i) { addAndMakeVisible(autos[i]); autos[i].setButtonText(u[i]); autos[i].onClick = [this, i] { autoType = i; refresh(); }; }
        for (auto* b : { &kind, &legato, &snap, &bars }) addAndMakeVisible(b);
        legato.addItemList({ "No Legato", "Legato Slide", "Hammer On / Pull Off" }, 1);
        snap.addItemList({ "1/4", "1/8", "1/16", "1/32" }, 1); snap.setSelectedId(3);
        for (int n : { 1, 2, 4, 8, 16, 32 }) bars.addItem(String(n) + " bars", n);
        bars.onChange = [this] { a.riffBars = bars.getSelectedId(); repaint(); };
        kind.onChange = [this] { const int k = kind.getSelectedId() - 1; change([k](RiffNote& n) { n.kind = k; }); };
        legato.onChange = [this] { const int k = legato.getSelectedId() - 1; change([k](RiffNote& n) { n.legato = k; }); };
        setWantsKeyboardFocus(true); refresh();
    }
    std::vector<RiffNote>& notes() { return a.riff[a.scene.load()]; }
    double step() const { return 1.0 / (1 << jmax(0, snap.getSelectedId() - 1)); }
    double total() const { return a.riffBars.load() * a.barQuarters(); }
    float X(double q) const { return (float) (LEFT + (q - scroll) * ppq); }
    double Q(int x) const { return jlimit(0.0, total(), scroll + (x - LEFT) / ppq); }
    double snapped(double q) const { return std::floor(q / step()) * step(); }
    int autoY() const { return TOP + 8 * LANE + 8; }
    Rectangle<float> box(const RiffNote& n) const { return { X(n.at), (float) (TOP + n.lane * LANE + 7), (float) (n.len * ppq) - 1, LANE - 14.0f }; }
    int hit(Point<int> p) { for (int i = (int) notes().size(); --i >= 0;) if (box(notes()[(size_t) i]).expanded(0, 6).contains(p.toFloat())) return i; return -1; }
    void push() { undo.push_back(notes()); if (undo.size() > 100) undo.erase(undo.begin()); }
    template <class F> void change(F f)
    {
        push(); { const SpinLock::ScopedLockType l(a.riffLock); for (auto& n : notes()) if (n.sel) f(n); } repaint();
    }
    void refresh()
    {
        for (int i = 0; i < 6; ++i) tools[i].setToggleState(i == tool, dontSendNotification);
        for (int i = 0; i < 5; ++i) autos[i].setToggleState(i == autoType, dontSendNotification);
        const bool has = cur >= 0 && cur < (int) notes().size();
        const int lane = has ? notes()[(size_t) cur].lane : 0;
        kind.clear(dontSendNotification);
        if (lane == 7) kind.addItemList(riffStrums, 1); else if (lane == 6) kind.addItemList({ "Slide Out(D#0)", "Slide In(D#0)" }, 1); else kind.addItemList(riffArts, 1);
        kind.setSelectedId(has ? notes()[(size_t) cur].kind + 1 : 1, dontSendNotification);
        legato.setSelectedId(has ? notes()[(size_t) cur].legato + 1 : 1, dontSendNotification);
        legato.setEnabled(has && lane < 6); bars.setSelectedId(a.riffBars.load(), dontSendNotification);
        repaint();
    }
    void act(int i)
    {
        if (i == 5) { if (onPlay) onPlay(); return; }
        if (i == 6) { setVisible(false); return; }
        if (i == 1 || i == 3) { clip.clear(); for (auto& n : notes()) if (n.sel) clip.push_back(n); if (i == 1) return; }
        if (i == 0 && undo.empty()) return;
        if (i != 0) push();
        {
            const SpinLock::ScopedLockType l(a.riffLock);
            auto& v = notes();
            if (i == 0) { v = undo.back(); undo.pop_back(); }
            if ((i == 2 || i == 3) && !clip.empty())   // paste after the copied block, on a whole beat
            {
                double from = 1.0e9, to = 0; for (auto& n : clip) { from = jmin(from, n.at); to = jmax(to, n.at + n.len); }
                for (auto& n : v) n.sel = false;
                for (auto n : clip) { n.at += std::ceil(to - 0.001) - std::floor(from); n.sel = true; v.push_back(n); }
            }
            if (i == 4) v.clear();
        }
        cur = -1; refresh();
    }
    void erase() { push(); { const SpinLock::ScopedLockType l(a.riffLock); auto& v = notes(); v.erase(std::remove_if(v.begin(), v.end(), [](const RiffNote& n) { return n.sel; }), v.end()); } cur = -1; refresh(); }
    void setAuto(Point<int> p, bool remove)
    {
        const int val = jlimit(0, 127, (autoY() + AUTO - p.y) * 127 / AUTO); const double q = snapped(Q(p.x));
        const SpinLock::ScopedLockType l(a.riffLock);
        if (autoType == 2) { for (auto& n : notes()) if (std::abs(X(n.at) - p.x) < 6) n.vel = jmax(1, val); }
        else
        {
            auto& v = a.riffAuto[a.scene.load()];
            v.erase(std::remove_if(v.begin(), v.end(), [&](const RiffAuto& m) { return m.type == autoType && std::abs(m.at - q) < step() * 0.5; }), v.end());
            if (!remove) v.push_back({ q, autoType, val });
        }
        repaint();
    }
    void chordMenu(int bar)
    {
        PopupMenu m; m.addItem(1, "Follow keyboard chord");
        for (int r = 0; r < 12; ++r) { PopupMenu s; for (int q = 0; q < 6; ++q) s.addItem(r * 6 + q + 2, roots[r] + quals[q]); m.addSubMenu(roots[r], s); }
        m.showMenuAsync({}, [safe = Component::SafePointer<Riffer>(this), bar](int id) { if (safe != nullptr && id > 0) { safe->a.riffChord[safe->a.scene.load()][bar] = id - 1; safe->repaint(); } });
    }
    void mouseDown(const MouseEvent& e) override
    {
        grabKeyboardFocus(); dragMode = 0;
        if (e.y >= getHeight() - 74 && e.y < getHeight() - 46) { dragMode = 4; mouseDrag(e); return; }
        if (e.x < LEFT) return;
        if (e.y >= TOP - 22 && e.y < TOP) { chordMenu(jlimit(0, 31, (int) (Q(e.x) / a.barQuarters()))); return; }
        if (e.y >= autoY()) { dragMode = 3; setAuto(e.getPosition(), e.mods.isPopupMenu()); return; }
        if (e.y < TOP || e.y >= TOP + 8 * LANE) return;
        int h = hit(e.getPosition());
        if (e.mods.isPopupMenu() || tool == ERASE) { if (h >= 0) { for (auto& n : notes()) n.sel = false; notes()[(size_t) h].sel = true; erase(); } return; }
        push();
        {
            const SpinLock::ScopedLockType l(a.riffLock);
            auto& v = notes();
            if (h < 0 && tool == PEN)
            {
                const int lane = (e.y - TOP) / LANE;
                v.push_back({ snapped(Q(e.x)), lane > 5 ? 1.0 : step() * 2, lane, lane < 6 ? riffOpen[lane] : 0, 80, 0, 0, false, false });
                h = (int) v.size() - 1;
            }
            if (h < 0) { for (auto& n : v) n.sel = false; cur = -1; dragMode = 5; }
            else
            {
                if (!v[(size_t) h].sel) { if (!e.mods.isShiftDown()) for (auto& n : v) n.sel = false; v[(size_t) h].sel = true; }
                cur = h; auto n = v[(size_t) h];
                if (tool == MUTE) v[(size_t) h].mute = !n.mute;
                else if (tool == CUT) { const double at = snapped(Q(e.x)); if (at > n.at && at < n.at + n.len) { v[(size_t) h].len = at - n.at; n.len -= at - n.at; n.at = at; v.push_back(n); } }
                else if (tool == GLUE)
                {
                    int next = -1;
                    for (int i = 0; i < (int) v.size(); ++i) if (i != h && v[(size_t) i].lane == n.lane && v[(size_t) i].at > n.at && (next < 0 || v[(size_t) i].at < v[(size_t) next].at)) next = i;
                    if (next >= 0) { v[(size_t) h].len = v[(size_t) next].at + v[(size_t) next].len - n.at; v.erase(v.begin() + next); cur = -1; }
                }
                else { dragMode = e.x > box(n).getRight() - 7 ? 2 : 1; grab = Q(e.x) - n.at; }
            }
        }
        refresh();
    }
    void mouseDrag(const MouseEvent& e) override
    {
        if (dragMode == 4) { scroll = jlimit(0.0, total(), (e.x - LEFT) * total() / jmax(1, getWidth() - LEFT - 10) - (getWidth() - LEFT) / ppq * 0.5); repaint(); return; }
        if (dragMode == 3) { setAuto(e.getPosition(), e.mods.isPopupMenu()); return; }
        {
            const SpinLock::ScopedLockType l(a.riffLock);
            auto& v = notes();
            if (dragMode == 5) { const auto area = Rectangle<int>(e.getMouseDownPosition(), e.getPosition()).toFloat(); for (auto& n : v) n.sel = area.intersects(box(n)); }
            if ((dragMode != 1 && dragMode != 2) || cur < 0 || cur >= (int) v.size()) { repaint(); return; }
            auto& n = v[(size_t) cur];
            if (dragMode == 2) n.len = jmax(step(), snapped(Q(e.x) + step() * 0.5) - n.at);
            else
            {
                const double d = jmax(0.0, snapped(Q(e.x) - grab + step() * 0.5)) - n.at;
                for (auto& m : v) if (m.sel) m.at = jmax(0.0, m.at + d);
                const int lane = jlimit(0, 5, (e.y - TOP) / LANE);
                if (n.lane < 6 && lane != n.lane) { n.pitch += riffOpen[lane] - riffOpen[n.lane]; n.lane = lane; }
            }
        }
        repaint();
    }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int h = hit(e.getPosition()), d = w.deltaY > 0 ? 1 : -1;
        if (e.mods.isCtrlDown()) ppq = jlimit(20.0, 400.0, ppq * (d > 0 ? 1.2 : 1 / 1.2));
        else if (h >= 0 && notes()[(size_t) h].lane < 6) { auto& n = notes()[(size_t) h]; n.pitch = jlimit(riffOpen[n.lane], riffOpen[n.lane] + 22, n.pitch + d); }
        else scroll = jlimit(0.0, total(), scroll - d * 1.0);
        repaint();
    }
    bool keyPressed(const KeyPress& k) override
    {
        const int c = k.getKeyCode(); const bool cmd = k.getModifiers().isCommandDown();
        if (c == KeyPress::escapeKey) act(6);
        else if (c == KeyPress::deleteKey || c == KeyPress::backspaceKey) erase();
        else if (cmd && c == 'A') { for (auto& n : notes()) n.sel = true; repaint(); }
        else if (cmd && c == 'Z') act(0);
        else if (cmd && c == 'C') act(1);
        else if (cmd && c == 'V') act(2);
        else if (cmd && c == 'D') act(3);
        else if (c == KeyPress::upKey || c == KeyPress::downKey) { const int d = c == KeyPress::upKey ? 1 : -1; change([d](RiffNote& n) { if (n.lane < 6) n.pitch = jlimit(riffOpen[n.lane], riffOpen[n.lane] + 22, n.pitch + d); }); }
        else return false;
        return true;
    }
    int shownScene = -1;
    void timerCallback() override   // undo history belongs to one scene
    {
        if (shownScene != a.scene.load()) { shownScene = a.scene.load(); cur = -1; undo.clear(); refresh(); }
        if (isVisible()) repaint();
    }
    void visibilityChanged() override { if (isVisible()) { startTimerHz(30); cur = -1; undo.clear(); refresh(); } else stopTimer(); }
    void resized() override
    {
        auto top = getLocalBounds().removeFromTop(40).reduced(8, 6);
        for (int i : { 0, 1, 2, 3, 4 }) acts[i].setBounds(top.removeFromLeft(90).reduced(3, 0));
        acts[6].setBounds(top.removeFromRight(90)); acts[5].setBounds(top.removeFromRight(90).reduced(6, 0));
        kind.setBounds(430, 44, 220, 26); legato.setBounds(660, 44, 180, 26);
        for (int i = 0; i < 5; ++i) autos[i].setBounds(8, autoY() + i * 28, LEFT - 16, 24);
        auto low = getLocalBounds().removeFromBottom(42).reduced(8, 6);
        for (auto& b : tools) b.setBounds(low.removeFromLeft(92).reduced(3, 0));
        snap.setBounds(low.removeFromRight(90)); bars.setBounds(low.removeFromRight(110).reduced(6, 0));
    }
    static Colour velColour(int v) { return Colour::fromHSV(jlimit(0.68f, 1.0f, 0.68f + (v - 50) / 77.0f * 0.32f), 0.85f, 0.65f, 1.0f); }
    void paint(Graphics& g) override
    {
        g.fillAll(Colour(0xff222224)); g.setFont(uiFont(12.0f));
        const int w = getWidth(), bottom = autoY() + AUTO; const double bar = a.barQuarters(), end = total();
        g.setColour(Colours::white);
        if (cur >= 0 && cur < (int) notes().size())
        {
            const auto& n = notes()[(size_t) cur];
            auto pos = [bar](double q) { return String((int) (q / bar) + 1) + "." + String((int) std::fmod(q, bar) + 1) + "." + String(roundToInt(std::fmod(q, 1.0) * 480)); };
            g.drawText(pos(n.at) + "      " + pos(n.at + n.len) + "      " + (n.lane < 6 ? MidiMessage::getMidiNoteName(n.pitch, true, true, 3) : String()) + "      Vel " + String(n.vel), 12, 44, 400, 26, Justification::centredLeft);
        }
        g.setColour(Colour(0xff005f87)); g.fillRect((float) LEFT, (float) TOP - 44, X(end) - LEFT, 20.0f);
        for (int k = 0; k * step() <= end + 0.001; ++k)
        {
            const double q = k * step(); const float x = X(q); if (x < LEFT || x > w) continue;
            const bool beat = std::fmod(q, 1.0) < 0.001, one = std::fmod(q, bar) < 0.001;
            g.setColour(Colours::white.withAlpha(one ? 0.45f : beat ? 0.2f : 0.07f)); g.fillRect(x, (float) TOP, 1.0f, (float) (bottom - TOP));
            if (beat && q < end) { g.setColour(Colours::white); g.drawText(String((int) (q / bar) + 1) + (one ? String() : "-" + String((int) std::fmod(q, bar) + 1)), (int) x + 3, TOP - 44, 40, 20, Justification::centredLeft); }
        }
        for (int b = 0; b < a.riffBars.load(); ++b)
        {
            const Rectangle<float> r(X(b * bar), (float) TOP - 22, (float) (bar * ppq) - 2, 20.0f); if (r.getRight() < LEFT || r.getX() > w) continue;
            const int c = a.riffChord[a.scene.load()][b].load() - 1;
            g.setColour(Colours::white.withAlpha(0.6f)); g.drawRoundedRectangle(r, 3.0f, 1.0f);
            g.drawText(c < 0 ? String("-") : roots[c / 6] + quals[c % 6], r.reduced(5, 0), Justification::centredLeft);
        }
        for (int i = 0; i < 8; ++i)
        {
            const int y = TOP + i * LANE + LANE / 2;
            g.setColour(Colours::white.withAlpha(i < 6 ? 0.5f : 0.12f)); g.fillRect(LEFT, y, w - LEFT, 1);
            g.setColour(Colours::white); g.drawText(i < 6 ? MidiMessage::getMidiNoteName(riffOpen[i], true, true, 3) : String(i == 6 ? "Slide" : "fx"), 20, y - 10, 60, 20, Justification::centredLeft);
        }
        {
            Graphics::ScopedSaveState keep(g); g.reduceClipRegion(LEFT, TOP, w - LEFT, bottom - TOP);
            for (auto& n : notes())
            {
                const auto r = box(n); const auto c = velColour(n.vel).withAlpha(n.mute ? 0.3f : 1.0f);
                if (n.sel) { g.setColour(Colours::white.withAlpha(0.25f)); g.fillRect(r.expanded(4)); }
                g.setColour(c); g.fillRect(r);
                g.setColour(Colours::white.withAlpha(n.sel ? 1.0f : 0.3f)); g.drawRect(r, 1.0f);
                g.setColour(Colours::white); g.drawText(n.lane < 6 ? MidiMessage::getMidiNoteName(n.pitch, true, true, 3) : n.lane == 6 ? String(n.kind ? "> in" : "< out") : riffStrumShort[jlimit(0, 10, n.kind)], r.reduced(3, 0), Justification::centredLeft, false);
                if (autoType == 2) { const float y = (float) bottom - n.vel * AUTO / 127.0f; g.setColour(c); g.fillRect(r.getX(), y, 2.0f, bottom - y); g.fillEllipse(r.getX() - 3, y - 4, 8, 8); }
            }
            g.setColour(Colour(0xff00adef));
            for (auto& m : a.riffAuto[a.scene.load()]) if (m.type == autoType) { const float y = (float) bottom - m.value * AUTO / 127.0f; g.fillRect(X(m.at), y, 2.0f, bottom - y); g.fillEllipse(X(m.at) - 3, y - 4, 8, 8); }
            if (const double at = a.riffAt.load(); at >= 0) { g.setColour(Colours::red); g.fillRect(X(at), (float) TOP, 2.0f, (float) (bottom - TOP)); }
        }
        const float ox = (float) LEFT, ow = (float) (w - LEFT - 10), oy = (float) getHeight() - 74;
        g.setColour(Colours::white.withAlpha(0.06f)); g.fillRect(ox, oy, ow, 28.0f);
        g.setColour(Colour(0xff00adef)); for (auto& n : notes()) g.fillRect(ox + (float) (n.at / end) * ow, oy + 3 + n.lane * 3, jmax(2.0f, (float) (n.len / end) * ow), 2.0f);
        g.setColour(Colours::white.withAlpha(0.5f)); g.drawRect(ox + (float) (scroll / end) * ow, oy, jmin(ow, (float) ((w - LEFT) / ppq / end) * ow), 28.0f, 1.0f);
    }
};
