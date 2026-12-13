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
 * Edits the caption files of the displayed image over the image view: "image.txt" (the caption of sd-scripts,
 * or tags), "image.caption" (a caption in natural language) and "image.json" (the captions of a captioner,
 * e.g. "caption_short", "caption_long" and a MOSS-Image layout in "moss_layout").
 * With several files, each has a title, which folds its texts.
 * Each caption candidate of a text file split by "---===---" lines has its own box, which can be added, removed,
 * moved and named (the comment of its separator line).
 * A caption in JSON (MOSS-Image, or a captioner's JSON) is edited in a box for each text (the summary, the items...),
 * or as JSON with the button of the header. The boxes of the items of a layout are drawn on the image.
 * It looks and moves like PromptOverlay, and is put at the bottom left by default (the prompt is at the bottom right).
 * Like the prompt, it is shown only for images that have a caption file. Its height fits the whole text,
 * with no scroll bars; only text taller than the view is cut, and scrolls with the wheel and the cursor.
 * Ctrl+S saves the captions, and the changes are also saved when the image changes or the editor is hidden
 */
class CaptionOverlay : public QFrame
{
    Q_OBJECT
public:
    explicit CaptionOverlay(QAbstractScrollArea* view);
    /**
     * @brief setImage edits the captions of an image file (hidden without a caption file, or for an empty path, e.g. for archives)
     */
    void setImage(const QString& imagePath);
    /**
     * @brief setOverlayEnabled shows or hides the editor ('Show Caption Editor')
     */
    void setOverlayEnabled(bool enabled);
    /**
     * @brief isModified a caption in the editor differs from its file
     */
    bool isModified() const;
    /**
     * @brief saveChanges saves the captions when they were modified and their image still exists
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
     * @brief The Candidate struct the widgets of a box: a caption candidate, or a text of a caption in JSON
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
        // the caption file (m_sources) of the box
        int source;
    };
    /**
     * @brief The MossField struct a text of a caption in JSON, edited in the box of a candidate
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
    /**
     * @brief The Source struct a caption file of the image and how it is edited
     */
    struct Source {
        CaptionFile file;
        // the file is a caption in JSON (it can be edited in its texts)
        bool json = false;
        // edited in its texts: the JSON, where its values are, the layout (for the boxes on the image)
        // and the text of each box. Empty when the file is edited as text
        QString jsonText;
        QHash<QString, JsonSpan> spans;
        MossLayout layout;
        QList<MossField> fields;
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
    /**
     * @brief firstBox the first box of a caption file (the boxes of a file follow each other), boxCount their number
     */
    int firstBox(int source) const;
    int boxCount(int source) const;
    /**
     * @brief setBoxes puts the texts (with their names or titles) of each caption file in the boxes
     */
    void setBoxes(const QList<QList<CaptionCandidate>>& boxes);
    /**
     * @brief arrangeBoxes puts the titles of the files and the boxes in the editor, and hides the folded ones
     */
    void arrangeBoxes();
    void addCandidate();
    void removeCandidate(QWidget* box);
    void moveCandidate(QWidget* box, int delta);
    QList<CaptionCandidate> editedCandidates(int source) const;
    bool isModified(int source) const;
    /**
     * @brief diskStamps the sizes and times of the caption files on the disk, to see whether another application changed them
     */
    QHash<QString, QString> diskStamps() const;
    /**
     * @brief load reads the caption files of the image into the boxes
     */
    void load();
    void save();
    /**
     * @brief updateState shows whether the captions are modified, the titles and the buttons of the boxes
     */
    void updateState();
    void updateButtons(QWidget* box, bool hovered);
    bool shouldShow() const;
    void updateVisibility();
    /**
     * @brief mossFields the texts of a caption in JSON, empty when it is not one: a MOSS-Image layout or caption,
     * or the JSON of a captioner with "caption_short", "caption_long"... and a layout in "moss_layout"
     */
    static QList<MossField> mossFields(const QString& json, MossLayout& layout, QHash<QString, JsonSpan>& spans);
    /**
     * @brief fieldTexts edits a caption file in its texts. false when it is not a caption in JSON
     */
    static bool fieldTexts(Source& source, const QString& json, QList<CaptionCandidate>& boxes);
    /**
     * @brief mossText the JSON of a file with the edited texts: only the changed values are written again
     */
    QString mossText(int source) const;
    /**
     * @brief toggleMossFields edits the captions in JSON as JSON, or in their texts
     */
    void toggleMossFields();
    void toggleFolded(int source);
    void updateLayoutBoxes();
    bool hasEditFocus() const;
    void focusText(int index);
    /**
     * @brief focusNext the next (or previous) box that is not folded, from a box
     */
    void focusNext(int index, int step);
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
    // the caption files of the image that exist, in the order of SUFFIXES
    QList<Source> m_sources;
    // the sizes and times of the files on the disk when they were read
    QHash<QString, QString> m_diskStamps;

    QWidget* m_header;
    QLabel* m_fileLabel;
    QToolButton* m_saveButton;
    QToolButton* m_addButton;
    QToolButton* m_mossButton;
    QWidget* m_boxes;
    QVBoxLayout* m_boxesLayout;
    QList<Candidate> m_candidates;
    QList<Candidate> m_spareCandidates;
    // the title of each file (shown with several files), reused
    QList<QToolButton*> m_sourceTitles;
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
