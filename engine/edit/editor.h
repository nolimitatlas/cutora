#pragma once
#include "operations.h"
#include <QObject>
#include <functional>

namespace cutora {

// Owns the open project and its history. Every change goes through edit(), so
// each one is exactly one undo step no matter how many clips it touches.
class Editor : public QObject {
    Q_OBJECT
public:
    explicit Editor(QObject *parent = nullptr);

    const Project &project() const { return m_now; }
    void reset(const Project &p); // forgets the history

    // Changes that share a non-empty `mergeKey` and arrive between beginGesture()
    // and endGesture() become one step, e.g. dragging a slider.
    bool edit(const QString &label, const std::function<void(Project &)> &change, const QString &mergeKey = {});
    // Like edit(), but starts again from the state before the gesture. Used for
    // dragging, where each mouse move replaces the previous attempt.
    bool preview(const QString &label, const std::function<void(Project &)> &change);
    void beginGesture();
    void endGesture();
    void cancelGesture();
    // Changes that are not the user's doing (proxy finished, file moved).
    // They are in every step of the history, too. `saved` false: nothing worth saving.
    void amend(const std::function<void(Project &)> &change, bool saved = true);

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString undoLabel() const { return m_undo.isEmpty() ? QString() : m_undo.last().label; }
    QString redoLabel() const { return m_redo.isEmpty() ? QString() : m_redo.last().label; }
    void undo();
    void redo();
    bool dirty() const { return !(m_now == m_saved); }
    void markSaved() { m_saved = m_now; }

    ops::Options options;

signals:
    void changed();

private:
    struct Step {
        QString label;
        Project before;
    };
    void push(const QString &label, const Project &before);

    Project m_now, m_saved, m_gestureStart;
    QList<Step> m_undo, m_redo;
    bool m_gesture = false, m_gesturePushed = false;
    QString m_gestureKey;
};

} // namespace cutora
