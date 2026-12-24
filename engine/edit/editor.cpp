#include "editor.h"

namespace cutora {

// Snapshots share unchanged data, so this bounds memory only in extreme sessions.
static constexpr int kMaxHistory = 5000;

Editor::Editor(QObject *parent) : QObject(parent), m_now(Project::create(QStringLiteral("Untitled"), 1920, 1080, {30, 1})), m_saved(m_now) {}

void Editor::reset(const Project &p)
{
    m_now = m_saved = p;
    m_undo.clear();
    m_redo.clear();
    m_gesture = false;
    emit changed();
}

void Editor::push(const QString &label, const Project &before)
{
    m_undo.append({label, before});
    if (m_undo.size() > kMaxHistory)
        m_undo.removeFirst();
    m_redo.clear();
}

bool Editor::edit(const QString &label, const std::function<void(Project &)> &change, const QString &mergeKey)
{
    Project next = m_now;
    change(next);
    if (next == m_now)
        return false;
    const bool merge = m_gesture && m_gesturePushed && !mergeKey.isEmpty() && mergeKey == m_gestureKey;
    if (!merge)
        push(label, m_now);
    if (m_gesture) {
        m_gesturePushed = true;
        m_gestureKey = mergeKey;
    }
    m_now = next;
    emit changed();
    return true;
}

bool Editor::preview(const QString &label, const std::function<void(Project &)> &change)
{
    if (!m_gesture)
        return edit(label, change);
    Project next = m_gestureStart;
    change(next);
    if (next == m_now)
        return false;
    if (!m_gesturePushed) {
        push(label, m_gestureStart);
        m_gesturePushed = true;
    }
    m_now = next;
    emit changed();
    return true;
}

void Editor::beginGesture()
{
    m_gesture = true;
    m_gesturePushed = false;
    m_gestureKey.clear();
    m_gestureStart = m_now;
}

void Editor::endGesture()
{
    if (m_gesture && m_gesturePushed && m_now == m_gestureStart && !m_undo.isEmpty())
        m_undo.removeLast(); // ended where it began
    m_gesture = false;
    m_gestureStart = {};
}

void Editor::cancelGesture()
{
    if (m_gesture && m_gesturePushed && !m_undo.isEmpty()) {
        m_undo.removeLast();
        m_now = m_gestureStart;
        emit changed();
    }
    m_gesture = false;
}

void Editor::amend(const std::function<void(Project &)> &change, bool saved)
{
    change(m_now);
    if (!saved)
        change(m_saved);
    for (auto *list : {&m_undo, &m_redo})
        for (Step &s : *list)
            change(s.before);
    emit changed();
}

void Editor::undo()
{
    if (m_undo.isEmpty())
        return;
    Step s = m_undo.takeLast();
    m_redo.append({s.label, m_now});
    m_now = s.before;
    m_gesture = false;
    emit changed();
}

void Editor::redo()
{
    if (m_redo.isEmpty())
        return;
    Step s = m_redo.takeLast();
    m_undo.append({s.label, m_now});
    m_now = s.before;
    m_gesture = false;
    emit changed();
}

} // namespace cutora
