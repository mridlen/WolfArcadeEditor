// Document.h - the open map, its file, selection and undo history.
#pragma once

#include "Map.h"
#include "Tools.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QUndoStack>

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject *parent = nullptr);

    uwmf::Map &map() { return m_map; }
    const uwmf::Map &map() const { return m_map; }

    // File state
    QString filePath;   // .wad or text file; empty = never saved
    QString lumpName = "MAP01";
    bool isTextFile() const;
    bool isModified() const { return !m_undo.isClean(); }
    void setClean() { m_undo.setClean(); }
    QUndoStack *undoStack() { return &m_undo; }

    // Replace everything (new/open).  Clears history.
    void reset(const uwmf::Map &m);

    // Edits.  Wrap any change in begin/end; one undo step per pair.  Nested
    // pairs merge into the outer one.  end() with no change pushes nothing.
    void beginEdit(const QString &text);
    void endEdit();
    // Convenience for a single immediate change.
    template <typename F>
    void edit(const QString &text, F f)
    {
        beginEdit(text);
        f(m_map);
        endEdit();
    }
    // Call after changing map() inside a begin/end pair to repaint.
    void touch() { emit changed(); }

    // Higher-level operations (call inside begin/end).
    void paintTile(int x, int y, int tile, int sectorForOpen);
    void paintSector(int x, int y, int sector);
    void paintZone(int x, int y, int zone);
    void paintTag(int x, int y, int tag);
    // Flood fill the region connected to (x,y) that matches the start cell's
    // value for the current layer.  layer: 0 tile, 1 sector, 2 zone, 3 tag.
    void floodFill(int x, int y, int layer, int value, int sectorForOpen);

    int currentPlane() const { return m_plane; }
    void setCurrentPlane(int p);

    // Selection
    QSet<int> selectedThings;
    QSet<int> selectedTriggers;
    void clearSelection();
    void selectThings(const QSet<int> &s);
    void selectTriggers(const QSet<int> &s);
    void deleteSelection();

    int nextFreeTag() const;

signals:
    void changed();          // map content changed
    void selectionChanged(); // selection changed
    void resetDone();        // whole map replaced
    void planeChanged();

private:
    void sanitizeSelection();

    uwmf::Map m_map;
    uwmf::Map m_before;
    QString m_editText;
    int m_editDepth = 0;
    int m_plane = 0;
    QUndoStack m_undo;
    friend class SnapshotCommand;
};
