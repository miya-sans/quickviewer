#ifndef CAPTIONOVERLAY_H
#define CAPTIONOVERLAY_H

#include <QFrame>
#include <QHash>
#include <QIcon>
#include <functional>

#include "captionfile.h"
#include "mosslayout.h"

class QAbstractScrollArea;
class QLabel;
class QLineEdit;
class QTextEdit;
class QToolButton;
class QVBoxLayout;

/**
 * @brief The CaptionOverlay class
 * Edits the caption file of the displayed image (the ".txt" file with the same name) over the image view.
 * Each caption candidate of a file split by "---===---" lines has its own box, which can be added, removed,
 * moved and named (the comment of its separator line).
 * It looks and moves like PromptOverlay, and is put at the bottom left by default (the prompt is at the bottom right).
 * Like the prompt, it is shown only for images that have a caption file. Its height fits the whole text,
 * with no scroll bars; only text taller than the view is cut, and scrolls with the wheel and the cursor
 * Ctrl+S saves the caption, and the changes are also saved when the image changes or the editor is hidden.
 * A caption in the JSON of MOSS-Image (a layout or a caption for training) is edited in a box for each text
 * (the summary, the items...), or as JSON with the button of the header. The boxes of the items are drawn on the image
 */
class CaptionOverlay : public QFrame
{
    Q_OBJECT
public:
    explicit CaptionOverlay(QAbstractScrollArea* view);
    /**
     * @brief setImage edits the caption of an image file (hidden without a caption file, or for an empty path, e.g. for archives)
     */
    void setImage(const QString& imagePath);
    /**
     * @brief setOverlayEnabled shows or hides the editor ('Show Caption Editor')
     */
    void setOverlayEnabled(bool enabled);
    /**
     * @brief isModified the caption in the editor differs from the file
     */
    bool isModified() const;
    /**
     * @brief saveChanges saves the caption when it was modified and its image still exists
     */
    void saveChanges();

signals:
    /**
     * @brief notify a message for the notification, e.g. 'Saved image.txt'
     */
    void notify(const QString& message);
    /**
     * @brief hideRequested the close button was pushed
     */
    void hideRequested();
    /**
     * @brief layoutBoxesChanged the boxes of the layout to draw on the image (an invalid layout hides them)
     * @param highlighted the item under the mouse or being edited, -1 for none
     */
    void layoutBoxesChanged(const QString& imagePath, const MossLayout& layout, int highlighted);

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    enum DragMode { NoDrag, Moving, Resizing };
    /**
     * @brief The Candidate struct the widgets of a caption candidate
     */
    struct Candidate {
        QWidget* box;
        QWidget* titleRow;
        QLineEdit* name;
        QTextEdit* text;
        QToolButton* up;
        QToolButton* down;
        QToolButton* copy;
        QToolButton* remove;
    };
    /**
     * @brief The MossField struct a text of a caption in the JSON of MOSS-Image, edited in the box of a candidate
     */
    struct MossField {
        QString title;
        // the path of the value in the JSON, e.g. "items/0/caption"
        QString path;
        // an array of strings, edited with commas
        bool list;
        // the item of the layout, -1 for the others
        int item;
        // the text of the edit when it was loaded or saved
        QString shown;
    };

    QToolButton* createButton(const QString& icon, const QString& toolTip, std::function<void()> clicked);
    Candidate createCandidate();
    /**
     * @brief appendCandidate adds an empty box at the end, reusing a hidden one when there is one.
     * The boxes are kept, because creating them is slow when the images are turned fast
     */
    void appendCandidate();
    /**
     * @brief releaseCandidate takes a box out of the editor and keeps it hidden for appendCandidate()
     */
    void releaseCandidate(int index);
    int indexOf(QWidget* box) const;
    void addCandidate();
    void removeCandidate(QWidget* box);
    void moveCandidate(QWidget* box, int delta);
    QList<CaptionCandidate> editedCandidates() const;
    /**
     * @brief load reads the caption file of the image into the boxes
     */
    void load();
    void save();
    /**
     * @brief updateState shows whether the caption is modified, the titles and the buttons of the boxes
     */
    void updateState();
    void updateButtons(QWidget* box, bool hovered);
    void updateVisibility();
    /**
     * @brief mossFields the texts of a caption in the JSON of MOSS-Image, empty when it is not one
     */
    static QList<MossField> mossFields(const QString& json, MossLayout& layout, QHash<QString, JsonSpan>& spans);
    /**
     * @brief loadMossFields shows a caption in the JSON of MOSS-Image in a box for each text. false when it is not one
     */
    bool loadMossFields(const QString& json);
    /**
     * @brief mossText the JSON with the edited texts: only the changed values are written again
     */
    QString mossText() const;
    bool isMossFields() const { return !m_mossFields.isEmpty(); }
    /**
     * @brief toggleMossFields edits the caption as JSON, or in its texts
     */
    void toggleMossFields();
    void updateLayoutBoxes();
    bool hasEditFocus() const;
    void focusText(int index);
    /**
     * @brief relayout sizes the texts and puts the editor at its place in the view
     */
    void relayout();
    QRect viewArea() const;
    Qt::Edges edgesAt(const QPoint& pos) const;
    void updateEdgeCursor(Qt::Edges edges);
    void updateAnchor(const QRect& rect, bool snap);
    void storeGeometry();
    void resetGeometry();
    void setHovered(bool hovered);

    QAbstractScrollArea* m_view;
    bool m_enabled;
    QString m_imagePath;
    CaptionFile m_file;

    QWidget* m_header;
    QLabel* m_fileLabel;
    QToolButton* m_saveButton;
    QToolButton* m_addButton;
    QToolButton* m_mossButton;
    QWidget* m_boxes;
    QVBoxLayout* m_boxesLayout;
    QList<Candidate> m_candidates;
    QList<Candidate> m_spareCandidates;
    // a caption in the JSON of MOSS-Image edited in its texts: the JSON, its layout, where its values are,
    // and the text of each box (empty when the caption is edited as text)
    QString m_mossSource;
    MossLayout m_mossLayout;
    QHash<QString, JsonSpan> m_mossSpans;
    QList<MossField> m_mossFields;
    // the caption file is in the JSON of MOSS-Image (the button to edit it in its texts is shown)
    bool m_mossDetected;
    // the box under the mouse, and the item whose boxes are drawn on the image (-2 for none)
    QWidget* m_hoveredBox;
    int m_boxesItem;
    // the icons are drawn once (from SVG)
    QHash<QString, QIcon> m_icons;

    // the width set by the user (the height always fits the text), the side of the view it stays at and the distance from it
    QSize m_customSize;
    Qt::Alignment m_alignment;
    QPoint m_offset;

    DragMode m_dragMode;
    Qt::Edges m_resizeEdges;
    QPoint m_pressGlobalPos;
    QRect m_pressGeometry;
};

#endif // CAPTIONOVERLAY_H
