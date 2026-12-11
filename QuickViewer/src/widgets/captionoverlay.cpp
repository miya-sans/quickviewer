#include <QtWidgets>
#include <algorithm>

#include "captionoverlay.h"
#include "qvapplication.h"

// distance from the edges of the view, the same as the notifications
#define OVERLAY_MARGIN 12
#define OVERLAY_DEFAULT_WIDTH 600
#define OVERLAY_MIN_WIDTH 240
// the frame and the margin around the contents are the left and right edges for resizing
#define OVERLAY_GRIP 5
#define SECTION_MARGIN 6
#define ROW_HEIGHT 20
// an editor dropped this near the center stays centered
#define CENTER_SNAP 24

static const QColor ICON_COLOR(0xc8, 0xc8, 0xc8);
static const QColor LABEL_COLOR(0x8c, 0x8c, 0x8c);

// The same appearance as the prompt overlay
static const char* OVERLAY_STYLESHEET =
    "#CaptionOverlay { background-color: rgba(0, 0, 0, 190); border: 1px solid rgba(255, 255, 255, 40); }"
    "#CaptionOverlay[hovered=\"true\"] { background-color: rgba(0, 0, 0, 225); }"
    "#CaptionOverlay QWidget { background: transparent; border: none; color: #dddddd; }"
    "#CaptionOverlay QLabel#captionLabel { color: #8c8c8c; }"
    "#CaptionOverlay QWidget#captionBox[first=\"false\"] { border-top: 1px solid rgba(255, 255, 255, 26); }"
    "#CaptionOverlay QWidget#captionBox[focused=\"true\"] { background-color: rgba(255, 255, 255, 14); }"
    "#CaptionOverlay QWidget#captionSourceRow { border-top: 1px solid rgba(255, 255, 255, 40); }"
    "#CaptionOverlay QWidget#captionSourceRow[first=\"true\"] { border-top: none; }"
    "#CaptionOverlay QToolButton#captionSourceTitle { padding: 0px 4px 0px 0px; color: #8c8c8c; }"
    "#CaptionOverlay QToolButton#captionSourceTitle:hover,"
    " #CaptionOverlay QToolButton#captionSourceTitle:pressed { background: transparent; color: #dddddd; }"
    "#CaptionOverlay QToolButton { padding: 0px; color: #8c8c8c; }"
    "#CaptionOverlay QToolButton:hover { background-color: rgba(255, 255, 255, 40); }"
    "#CaptionOverlay QToolButton:pressed { background-color: rgba(255, 255, 255, 80); }"
    "#CaptionOverlay QLineEdit { padding: 0px; margin: 0px; color: #8c8c8c; selection-background-color: #5c5c5c; selection-color: #ffffff; }"
    "#CaptionOverlay QLineEdit:focus { color: #dddddd; }"
    "#CaptionOverlay QTextEdit { padding: 0px; margin: 0px; selection-background-color: #5c5c5c; selection-color: #ffffff; }";

namespace {

/**
 * @brief execMenu shows a context menu of an edit.
 * The menu belongs to the main window so that it has the style of the theme
 */
void execMenu(QMenu* menu, QWidget* edit, const QPoint& globalPos)
{
    menu->setParent(edit->window(), menu->windowFlags());
    menu->exec(globalPos);
    delete menu;
}

/**
 * @brief The CaptionTextEdit class
 * The plain text of a caption. The wheel scrolls it, but never zooms it
 */
class CaptionTextEdit : public QTextEdit
{
public:
    explicit CaptionTextEdit(QWidget* parent)
        : QTextEdit(parent)
    {
        setAcceptRichText(false);
        setFocusPolicy(Qt::ClickFocus);
        setFrameShape(QFrame::NoFrame);
        // no scroll bars: the editor fits the text, and a text taller than the view scrolls with the wheel and the cursor
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        document()->setDocumentMargin(0);
        viewport()->setCursor(Qt::IBeamCursor);
        connect(document(), &QTextDocument::contentsChanged, this, [this] { m_measuredWidth = -1; });
    }
    struct Heights {
        int line;
        int lines;
        int all;
    };
    /**
     * @brief contentHeights heights of the text in the width: its first line, its first lines and all of it.
     * The lines are measured in the layout, because fallback fonts (e.g. Japanese) make them taller than the font.
     * One layout gives all of them: laying out a copy of the text three times was slow when the images are turned fast
     */
    Heights contentHeights(int width, int lines) const
    {
        // measured again only when the text, the font or the width changed (the overlay is laid out several times per image)
        if(width == m_measuredWidth && lines == m_measuredLines)
            return m_measured;
        QScopedPointer<QTextDocument> doc(document()->clone());
        doc->setDefaultFont(font());
        doc->setDefaultTextOption(document()->defaultTextOption());
        doc->setDocumentMargin(0);
        doc->setTextWidth(width);
        // lays out the whole document
        const int all = qCeil(doc->size().height());
        Heights heights{all, all, all};
        int count = 0;
        for(QTextBlock block = doc->begin(); block.isValid() && count < lines; block = block.next()) {
            const QTextLayout* layout = block.layout();
            for(int i = 0; i < layout->lineCount() && count < lines; i++) {
                const QTextLine line = layout->lineAt(i);
                const int bottom = qMin(all, qCeil(layout->position().y() + line.y() + line.height()));
                if(++count == 1)
                    heights.line = bottom;
                if(count == lines)
                    heights.lines = bottom;
            }
        }
        m_measuredWidth = width;
        m_measuredLines = lines;
        m_measured = heights;
        return heights;
    }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        // Ctrl+Wheel zooms the image, so the text is not zoomed
        if(event->modifiers() & Qt::ControlModifier) {
            event->ignore();
            return;
        }
        QTextEdit::wheelEvent(event);
    }
    void contextMenuEvent(QContextMenuEvent* event) override
    {
        execMenu(createStandardContextMenu(event->pos()), this, event->globalPos());
        event->accept();
    }
    void changeEvent(QEvent* event) override
    {
        if(event->type() == QEvent::FontChange)
            m_measuredWidth = -1;
        QTextEdit::changeEvent(event);
    }

private:
    mutable int m_measuredWidth = -1;
    mutable int m_measuredLines = 0;
    mutable Heights m_measured = {0, 0, 0};
};

/**
 * @brief The CaptionNameEdit class
 * The name of a caption candidate, which looks like a label
 */
class CaptionNameEdit : public QLineEdit
{
public:
    explicit CaptionNameEdit(QWidget* parent)
        : QLineEdit(parent)
    {
        setFrame(false);
        setFocusPolicy(Qt::ClickFocus);
    }

protected:
    void contextMenuEvent(QContextMenuEvent* event) override
    {
        execMenu(createStandardContextMenu(), this, event->globalPos());
        event->accept();
    }
};

QFont smallFont(QFont font)
{
    if(font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * 0.9);
    else
        font.setPixelSize(qMax(8, font.pixelSize() * 9 / 10));
    return font;
}

/**
 * @brief setStyleProperty sets a property used by the style sheet, and applies the style again when it changes
 */
void setStyleProperty(QWidget* widget, const char* name, bool value)
{
    if(widget->property(name).isValid() && widget->property(name).toBool() == value)
        return;
    widget->setProperty(name, value);
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

/**
 * @brief captionSuffixes the caption files of an image, in this order: the caption of sd-scripts (or tags),
 * a caption in natural language, and the JSON of a captioner
 */
const QStringList& captionSuffixes()
{
    static const QStringList suffixes = {QStringLiteral("txt"), QStringLiteral("caption"), QStringLiteral("json")};
    return suffixes;
}

} // namespace

CaptionOverlay::CaptionOverlay(QAbstractScrollArea *view)
    : QFrame(view)
    , m_view(view)
    , m_enabled(qApp->ShowCaptionOverlay())
    , m_addButton(nullptr)
    , m_mossButton(nullptr)
    , m_hoveredBox(nullptr)
    , m_boxesItem(-2)
    , m_customSize(qApp->CaptionOverlaySize())
    , m_alignment(Qt::Alignment(qApp->CaptionOverlayAlignment()))
    , m_offset(qApp->CaptionOverlayOffset())
    , m_dragMode(NoDrag)
    , m_resizeEdges()
{
    setObjectName("CaptionOverlay");
    setStyleSheet(OVERLAY_STYLESHEET);
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);

    // the header shows the file. Dragging it moves the editor
    m_header = new QWidget(this);
    m_header->setFixedHeight(ROW_HEIGHT);
    m_header->setCursor(Qt::ArrowCursor);
    m_header->setToolTip(tr("Drag to move the caption editor, double-click to put it back at the bottom left"));
    m_fileLabel = new QLabel(m_header);
    m_fileLabel->setObjectName("captionLabel");
    m_fileLabel->setFont(smallFont(font()));
    m_saveButton = createButton("save", tr("Save the caption (Ctrl+S)"), [this] { save(); });
    m_addButton = createButton("plus", tr("Add a caption candidate (a \"%1\" line)").arg(CaptionFile::Separator),
                               [this] { addCandidate(); });
    // a caption in JSON (MOSS-Image, a captioner) is edited in its texts or as JSON
    m_mossButton = createButton("braces", QString(), [this] { toggleMossFields(); });
    m_icons.insert("rects", qApp->flatIcon("rects", ICON_COLOR));
    m_icons.insert("folded", qApp->flatIcon("chevron-right", LABEL_COLOR));
    m_icons.insert("unfolded", qApp->flatIcon("chevron-down", LABEL_COLOR));
    m_mossButton->hide();
    QHBoxLayout* headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(SECTION_MARGIN, 0, 0, 0);
    headerLayout->setSpacing(2);
    headerLayout->addWidget(m_fileLabel);
    headerLayout->addStretch(1);
    headerLayout->addWidget(m_mossButton);
    headerLayout->addWidget(m_addButton);
    headerLayout->addWidget(m_saveButton);
    headerLayout->addWidget(createButton("close", tr("Hide the caption editor"), [this] { emit hideRequested(); }));

    // a box for each caption candidate, and the titles of the files
    m_boxes = new QWidget(this);
    m_boxesLayout = new QVBoxLayout(m_boxes);
    m_boxesLayout->setContentsMargins(0, 0, 0, 0);
    m_boxesLayout->setSpacing(0);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(OVERLAY_GRIP - 1, OVERLAY_GRIP - 1, OVERLAY_GRIP - 1, OVERLAY_GRIP - 1);
    layout->setSpacing(0);
    layout->addWidget(m_header);
    layout->addWidget(m_boxes);
    layout->addStretch(1);

    // the viewport is resized with the window and when scroll bars appear.
    // It is replaced when the renderer changes, so the view is also watched
    m_view->installEventFilter(this);
    m_view->viewport()->installEventFilter(this);
    hide();
}

void CaptionOverlay::setImage(const QString &imagePath)
{
    if(imagePath == m_imagePath) {
        // the same image (e.g. the folder was reloaded, or the image was loaded after the page changed) keeps the changes
        // in the editor, and shows the files again when they were changed by another application (their sizes and times).
        // Otherwise nothing is done: this is called twice for each page
        if(m_enabled && !imagePath.isEmpty() && !isModified() && diskStamps() != m_diskStamps) {
            load();
            updateVisibility();
        } else if(isVisible() != shouldShow()) {
            updateVisibility();
        }
        return;
    }
    saveChanges();
    m_imagePath = imagePath;
    if(m_enabled && !imagePath.isEmpty())
        load();
    updateVisibility();
}

void CaptionOverlay::setOverlayEnabled(bool enabled)
{
    if(!enabled)
        saveChanges();
    m_enabled = enabled;
    // the files may have been changed while the editor was hidden
    if(enabled && !m_imagePath.isEmpty())
        load();
    updateVisibility();
}

bool CaptionOverlay::isModified() const
{
    for(int i = 0; i < m_sources.size(); i++) {
        if(isModified(i))
            return true;
    }
    return false;
}

bool CaptionOverlay::isModified(int source) const
{
    if(m_imagePath.isEmpty() || source < 0 || source >= m_sources.size() || m_sources[source].file.imagePath() != m_imagePath
            || boxCount(source) == 0)
        return false;
    return CaptionFile::serialize(editedCandidates(source)) != m_sources[source].file.savedText();
}

void CaptionOverlay::saveChanges()
{
    // the captions of a deleted image are not written again
    if(isModified() && QFileInfo::exists(m_imagePath))
        save();
}

bool CaptionOverlay::eventFilter(QObject *obj, QEvent *event)
{
    if(obj == m_view || obj == m_view->viewport()) {
        // the viewport is laid out after the view is resized
        if(event->type() == QEvent::Resize && isVisible())
            QMetaObject::invokeMethod(this, [this] { relayout(); }, Qt::QueuedConnection);
        return false;
    }
    QWidget* widget = qobject_cast<QWidget*>(obj);
    // the buttons of a box are shown under the mouse
    if((event->type() == QEvent::Enter || event->type() == QEvent::Leave) && indexOf(widget) >= 0) {
        updateButtons(widget, event->type() == QEvent::Enter);
        if(event->type() == QEvent::Enter)
            m_hoveredBox = widget;
        else if(m_hoveredBox == widget)
            m_hoveredBox = nullptr;
        updateLayoutBoxes();
        return false;
    }
    const bool isText = qobject_cast<QTextEdit*>(obj) != nullptr;
    const bool isName = qobject_cast<QLineEdit*>(obj) != nullptr;
    if(!(isText || isName) || !widget->parentWidget())
        return QFrame::eventFilter(obj, event);
    // the box of the text or the name
    QWidget* box = isText ? widget->parentWidget() : widget->parentWidget()->parentWidget();
    const int index = indexOf(box);
    switch(event->type()) {
    case QEvent::ShortcutOverride: {
        // the keys are typed into the caption instead of turning pages. Only the function keys stay shortcuts
        QKeyEvent* key = static_cast<QKeyEvent*>(event);
        if(key->key() >= Qt::Key_F1 && key->key() <= Qt::Key_F35)
            break;
        key->accept();
        return true;
    }
    case QEvent::KeyPress: {
        QKeyEvent* key = static_cast<QKeyEvent*>(event);
        // Esc gives the keys back to the image
        if(key->key() == Qt::Key_Escape) {
            m_view->setFocus(Qt::OtherFocusReason);
            return true;
        }
        if(key->matches(QKeySequence::Save)) {
            save();
            return true;
        }
        if(index < 0 || (key->modifiers() & (Qt::ControlModifier | Qt::AltModifier)))
            break;
        // Enter in the name goes to its text, Tab to the next caption
        if(isName && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter || key->key() == Qt::Key_Tab)) {
            focusText(index);
            return true;
        }
        if(key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            focusNext(index, key->key() == Qt::Key_Backtab ? -1 : 1);
            return true;
        }
        break;
    }
    case QEvent::FocusIn:
    case QEvent::FocusOut:
        // the box being edited is lighter, and its item is highlighted on the image
        if(isText && index >= 0) {
            setStyleProperty(box, "focused", event->type() == QEvent::FocusIn);
            updateLayoutBoxes();
        }
        break;
    default:
        break;
    }
    return QFrame::eventFilter(obj, event);
}

void CaptionOverlay::mousePressEvent(QMouseEvent *event)
{
    // nothing reaches the image view under the editor
    event->accept();
    if(event->button() != Qt::LeftButton)
        return;
    const QPoint pos = mapFromGlobal(event->globalPosition().toPoint());
    m_resizeEdges = edgesAt(pos);
    if(m_resizeEdges)
        m_dragMode = Resizing;
    else if(m_header->geometry().contains(pos))
        m_dragMode = Moving;
    else
        return;
    m_pressGlobalPos = event->globalPosition().toPoint();
    m_pressGeometry = geometry();
}

void CaptionOverlay::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    const QPoint globalPos = event->globalPosition().toPoint();
    if(m_dragMode == NoDrag) {
        updateEdgeCursor(edgesAt(mapFromGlobal(globalPos)));
        return;
    }
    const QPoint delta = globalPos - m_pressGlobalPos;
    const QRect bounds = viewArea();
    if(m_dragMode == Moving) {
        QRect rect = m_pressGeometry.translated(delta);
        rect.moveLeft(qMax(bounds.left(), qMin(rect.left(), bounds.right() + 1 - rect.width())));
        rect.moveTop(qMax(bounds.top(), qMin(rect.top(), bounds.bottom() + 1 - rect.height())));
        move(rect.topLeft());
        return;
    }
    // only the width is resized, the height always fits the text
    QRect rect = m_pressGeometry;
    const int minWidth = qMin(OVERLAY_MIN_WIDTH, bounds.width());
    if(m_resizeEdges & Qt::LeftEdge)
        rect.setLeft(qMin(qMax(bounds.left(), rect.left() + delta.x()), rect.right() + 1 - minWidth));
    if(m_resizeEdges & Qt::RightEdge)
        rect.setRight(qMax(qMin(bounds.right(), rect.right() + delta.x()), rect.left() + minWidth - 1));
    m_customSize = QSize(rect.width(), -1);
    updateAnchor(rect, false);
    relayout();
}

void CaptionOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if(m_dragMode == NoDrag)
        return;
    const bool moved = m_dragMode == Moving;
    m_dragMode = NoDrag;
    updateAnchor(geometry(), moved);
    storeGeometry();
    relayout();
}

void CaptionOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
    if(event->button() == Qt::LeftButton && m_header->geometry().contains(mapFromGlobal(event->globalPosition().toPoint())))
        resetGeometry();
}

void CaptionOverlay::wheelEvent(QWheelEvent *event)
{
    // the wheel over the editor never turns pages or zooms
    event->accept();
}

void CaptionOverlay::contextMenuEvent(QContextMenuEvent *event)
{
    event->accept();
}

void CaptionOverlay::enterEvent(QEnterEvent *event)
{
    setHovered(true);
    QFrame::enterEvent(event);
    updateLayoutBoxes();
}

void CaptionOverlay::leaveEvent(QEvent *event)
{
    setHovered(false);
    if(m_dragMode == NoDrag)
        setCursor(Qt::ArrowCursor);
    QFrame::leaveEvent(event);
    m_hoveredBox = nullptr;
    updateLayoutBoxes();
}

QToolButton *CaptionOverlay::createButton(const QString &icon, const QString &toolTip, std::function<void()> clicked)
{
    QToolButton* button = new QToolButton(this);
    if(!m_icons.contains(icon))
        m_icons.insert(icon, qApp->flatIcon(icon, ICON_COLOR));
    button->setIcon(m_icons.value(icon));
    button->setIconSize(QSize(12, 12));
    button->setFixedSize(ROW_HEIGHT, ROW_HEIGHT);
    button->setToolTip(toolTip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::ArrowCursor);
    connect(button, &QToolButton::clicked, this, clicked);
    return button;
}

CaptionOverlay::Candidate CaptionOverlay::createCandidate()
{
    Candidate c;
    c.source = -1;
    c.box = new QWidget(m_boxes);
    c.box->setObjectName("captionBox");
    c.box->setAttribute(Qt::WA_StyledBackground);
    c.box->setCursor(Qt::ArrowCursor);
    c.box->hide();
    QWidget* box = c.box;

    // the title row: the name and the buttons shown under the mouse
    c.titleRow = new QWidget(c.box);
    c.titleRow->setFixedHeight(ROW_HEIGHT);
    c.name = new CaptionNameEdit(c.titleRow);
    c.name->setFont(smallFont(font()));
    c.up = createButton("chevron-up", tr("Move up"), [this, box] { moveCandidate(box, -1); });
    c.down = createButton("chevron-down", tr("Move down"), [this, box] { moveCandidate(box, 1); });
    c.copy = createButton("copy", tr("Copy this caption"), [this, box] {
        const int index = indexOf(box);
        if(index < 0)
            return;
        QGuiApplication::clipboard()->setText(m_candidates[index].text->toPlainText());
        emit notify(tr("Copied the caption"));
    });
    c.remove = createButton("trash", tr("Remove this caption"), [this, box] { removeCandidate(box); });
    QHBoxLayout* titleLayout = new QHBoxLayout(c.titleRow);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(0);
    titleLayout->addWidget(c.name, 1);
    for(QToolButton* button : {c.up, c.down, c.copy, c.remove}) {
        // hidden without moving the others
        QSizePolicy policy = button->sizePolicy();
        policy.setRetainSizeWhenHidden(true);
        button->setSizePolicy(policy);
        button->hide();
        titleLayout->addWidget(button);
    }

    c.text = new CaptionTextEdit(c.box);
    // the texts always have fixed heights, set by relayout()
    c.text->setFixedHeight(ROW_HEIGHT);
    QVBoxLayout* layout = new QVBoxLayout(c.box);
    layout->setContentsMargins(SECTION_MARGIN, 0, SECTION_MARGIN, SECTION_MARGIN);
    layout->setSpacing(0);
    layout->addWidget(c.titleRow);
    layout->addWidget(c.text);

    connect(c.text, &QTextEdit::textChanged, this, [this] {
        updateState();
        relayout();
    });
    connect(c.name, &QLineEdit::textEdited, this, [this] { updateState(); });
    c.box->installEventFilter(this);
    c.text->installEventFilter(this);
    c.name->installEventFilter(this);
    return c;
}

int CaptionOverlay::indexOf(QWidget *box) const
{
    for(int i = 0; i < m_candidates.size(); i++) {
        if(m_candidates[i].box == box)
            return i;
    }
    return -1;
}

int CaptionOverlay::firstBox(int source) const
{
    for(int i = 0; i < m_candidates.size(); i++) {
        if(m_candidates[i].source == source)
            return i;
    }
    return int(m_candidates.size());
}

int CaptionOverlay::boxCount(int source) const
{
    int count = 0;
    for(const Candidate& c : m_candidates) {
        if(c.source == source)
            count++;
    }
    return count;
}

void CaptionOverlay::appendCandidate()
{
    // the callers put it in the editor with arrangeBoxes()
    m_candidates << (m_spareCandidates.isEmpty() ? createCandidate() : m_spareCandidates.takeLast());
}

void CaptionOverlay::releaseCandidate(int index)
{
    Candidate c = m_candidates.takeAt(index);
    m_boxesLayout->removeWidget(c.box);
    c.box->hide();
    if(m_hoveredBox == c.box)
        m_hoveredBox = nullptr;
    QSignalBlocker textBlocker(c.text);
    QSignalBlocker nameBlocker(c.name);
    c.name->clear();
    c.text->clear();
    c.source = -1;
    m_spareCandidates << c;
}

void CaptionOverlay::setBoxes(const QList<QList<CaptionCandidate>> &boxes)
{
    int total = 0;
    for(const QList<CaptionCandidate>& texts : boxes)
        total += texts.size();
    while(m_candidates.size() > total)
        releaseCandidate(m_candidates.size() - 1);
    while(m_candidates.size() < total)
        appendCandidate();
    int index = 0;
    for(int s = 0; s < boxes.size(); s++) {
        for(int k = 0; k < boxes[s].size(); k++, index++) {
            Candidate& c = m_candidates[index];
            c.source = s;
            QSignalBlocker textBlocker(c.text);
            QSignalBlocker nameBlocker(c.name);
            if(c.name->text() != boxes[s][k].name)
                c.name->setText(boxes[s][k].name);
            // a text is set only when it changed (setting and laying it out is the slow part when the pages are turned fast).
            // The undo history of the previous image is cleared in both cases
            if(c.text->toPlainText() != boxes[s][k].text) {
                c.text->setPlainText(boxes[s][k].text);
            } else {
                c.text->document()->clearUndoRedoStacks();
            }
            if(c.text->textCursor().position() != 0)
                c.text->moveCursor(QTextCursor::Start);
            // what the edit gives back (e.g. no-break spaces become spaces), so that an unchanged text is not written again
            if(s < m_sources.size() && k < m_sources[s].fields.size())
                m_sources[s].fields[k].shown = c.text->toPlainText();
        }
    }
    arrangeBoxes();
}

void CaptionOverlay::arrangeBoxes()
{
    while(QLayoutItem* item = m_boxesLayout->takeAt(0))
        delete item;
    // each file has a title when there are several, which folds its boxes
    const bool titles = m_sources.size() > 1;
    const QStringList folded = qApp->CaptionOverlayFolded();
    for(int s = 0; s < m_sources.size(); s++) {
        if(s == m_sourceTitles.size()) {
            QWidget* row = new QWidget(m_boxes);
            row->setObjectName("captionSourceRow");
            row->setAttribute(Qt::WA_StyledBackground);
            row->setFixedHeight(ROW_HEIGHT);
            QToolButton* title = new QToolButton(row);
            title->setObjectName("captionSourceTitle");
            title->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            title->setIconSize(QSize(8, 8));
            title->setFont(smallFont(font()));
            title->setFocusPolicy(Qt::NoFocus);
            title->setCursor(Qt::ArrowCursor);
            connect(title, &QToolButton::clicked, this, [this, s] { toggleFolded(s); });
            QHBoxLayout* rowLayout = new QHBoxLayout(row);
            rowLayout->setContentsMargins(SECTION_MARGIN - 2, 0, SECTION_MARGIN, 0);
            rowLayout->setSpacing(0);
            rowLayout->addWidget(title);
            rowLayout->addStretch(1);
            m_sourceTitles << title;
        }
        QWidget* row = m_sourceTitles[s]->parentWidget();
        const bool isFolded = titles && folded.contains(m_sources[s].file.suffix());
        m_sourceTitles[s]->setIcon(m_icons.value(isFolded ? "folded" : "unfolded"));
        setStyleProperty(row, "first", s == 0);
        if(titles)
            m_boxesLayout->addWidget(row);
        row->setVisible(titles);
        for(int i = firstBox(s), end = i + boxCount(s); i < end; i++) {
            m_boxesLayout->addWidget(m_candidates[i].box);
            m_candidates[i].box->setVisible(!isFolded);
        }
    }
    for(int s = m_sources.size(); s < m_sourceTitles.size(); s++)
        m_sourceTitles[s]->parentWidget()->hide();
}

void CaptionOverlay::addCandidate()
{
    // to the file of the box being edited, else to the first file edited as text
    int source = -1;
    for(const Candidate& c : std::as_const(m_candidates)) {
        if(c.text->hasFocus() && m_sources[c.source].fields.isEmpty())
            source = c.source;
    }
    for(int s = 0; s < m_sources.size() && source < 0; s++) {
        if(m_sources[s].fields.isEmpty())
            source = s;
    }
    if(source < 0)
        return;
    const int index = firstBox(source) + boxCount(source);
    Candidate c = m_spareCandidates.isEmpty() ? createCandidate() : m_spareCandidates.takeLast();
    c.source = source;
    m_candidates.insert(index, c);
    // its file is unfolded
    QStringList folded = qApp->CaptionOverlayFolded();
    if(folded.removeAll(m_sources[source].file.suffix()) > 0)
        qApp->setCaptionOverlayFolded(folded);
    arrangeBoxes();
    updateState();
    relayout();
    focusText(index);
}

void CaptionOverlay::removeCandidate(QWidget *box)
{
    const int index = indexOf(box);
    if(index < 0)
        return;
    const int source = m_candidates[index].source;
    if(!m_sources[source].fields.isEmpty() || boxCount(source) <= 1)
        return;
    const bool focused = hasEditFocus();
    releaseCandidate(index);
    updateState();
    relayout();
    if(focused)
        focusText(qMin(index, firstBox(source) + boxCount(source) - 1));
}

void CaptionOverlay::moveCandidate(QWidget *box, int delta)
{
    const int index = indexOf(box);
    const int to = index + delta;
    // only among the candidates of its file
    if(index < 0 || to < 0 || to >= m_candidates.size() || m_candidates[to].source != m_candidates[index].source)
        return;
    m_candidates.move(index, to);
    arrangeBoxes();
    updateState();
    relayout();
}

QList<CaptionCandidate> CaptionOverlay::editedCandidates(int source) const
{
    if(!m_sources[source].fields.isEmpty())
        return {CaptionCandidate{QString(), mossText(source)}};
    QList<CaptionCandidate> candidates;
    for(const Candidate& c : m_candidates) {
        if(c.source == source)
            candidates << CaptionCandidate{c.name->text().simplified(), c.text->toPlainText()};
    }
    return candidates;
}

QHash<QString, QString> CaptionOverlay::diskStamps() const
{
    QHash<QString, QString> stamps;
    for(const QString& suffix : captionSuffixes()) {
        const QFileInfo info(CaptionFile::captionPath(m_imagePath, suffix));
        if(info.exists())
            stamps.insert(suffix, QString("%1 %2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()));
    }
    return stamps;
}

void CaptionOverlay::load()
{
    const bool focused = hasEditFocus();
    // before reading, so that a file changed meanwhile is read again
    m_diskStamps = diskStamps();
    m_sources.clear();
    QList<QList<CaptionCandidate>> boxes;
    for(const QString& suffix : captionSuffixes()) {
        Source source;
        source.file.load(m_imagePath, suffix);
        if(!source.file.exists())
            continue;
        const QList<CaptionCandidate> candidates = source.file.candidates();
        QList<CaptionCandidate> texts;
        // a caption in JSON is edited in its texts (the check is quick for other captions)
        if(candidates.size() == 1 && candidates.first().name.isEmpty() && fieldTexts(source, candidates.first().text, texts)) {
            source.json = true;
            if(!qApp->CaptionOverlayMossFields()) {
                source.jsonText.clear();
                source.spans.clear();
                source.layout = MossLayout();
                source.fields.clear();
                texts = candidates;
            }
        } else if(suffix == "json") {
            // other JSON files of images (e.g. metadata) are not captions
            continue;
        } else {
            texts = candidates;
        }
        m_sources << source;
        boxes << texts;
    }
    // the callers lay it out with updateVisibility()
    setBoxes(boxes);
    updateState();
    // the editing goes on with the next image
    if(focused && !hasEditFocus())
        focusNext(-1, 1);
}

void CaptionOverlay::save()
{
    if(m_imagePath.isEmpty() || m_sources.isEmpty() || m_sources.first().file.imagePath() != m_imagePath)
        return;
    QStringList saved, failed;
    for(int s = 0; s < m_sources.size(); s++) {
        Source& source = m_sources[s];
        const QString name = QFileInfo(source.file.path()).fileName();
        // the files on the disk already have the texts that were not changed
        if(!isModified(s)) {
            saved << name;
            continue;
        }
        if(!source.file.save(editedCandidates(s))) {
            failed << name;
            continue;
        }
        saved << name;
        if(!source.fields.isEmpty()) {
            // the saved JSON is the source of the next changes (the edits keep their cursors and undo)
            source.jsonText = source.file.candidates().first().text;
            source.spans = MossLayout::valueSpans(source.jsonText);
            const int first = firstBox(s);
            for(int k = 0; k < source.fields.size() && first + k < m_candidates.size(); k++)
                source.fields[k].shown = m_candidates[first + k].text->toPlainText();
        }
    }
    m_diskStamps = diskStamps();
    if(!failed.isEmpty())
        emit notify(tr("Could not save %1").arg(failed.join(", ")));
    else
        emit notify(tr("Saved %1").arg(saved.join(", ")));
    updateState();
}

void CaptionOverlay::updateState()
{
    if(m_candidates.isEmpty() || m_sources.isEmpty())
        return;
    // the file, or the image with several files
    const QString name = m_sources.size() > 1 ? QFileInfo(m_imagePath).completeBaseName()
                                              : QFileInfo(m_sources.first().file.path()).fileName();
    if(isModified())
        m_fileLabel->setText(QString("%1  %2").arg(name, QChar(0x2022)));
    else
        m_fileLabel->setText(name);
    QStringList paths;
    bool text = false, json = false;
    for(int s = 0; s < m_sources.size(); s++) {
        const Source& source = m_sources[s];
        paths << QDir::toNativeSeparators(source.file.path());
        text = text || source.fields.isEmpty();
        json = json || source.json;
        if(s < m_sourceTitles.size()) {
            const QString suffix = source.file.suffix();
            m_sourceTitles[s]->setText(isModified(s) ? QString("%1  %2").arg(suffix, QChar(0x2022)) : suffix);
            m_sourceTitles[s]->setToolTip(tr("%1\nClick to fold or unfold").arg(paths.last()));
        }
    }
    m_fileLabel->setToolTip(paths.join('\n'));

    // candidates are added to text files. The captions in JSON are edited in their texts or as JSON
    m_addButton->setVisible(text);
    m_mossButton->setVisible(json);
    const bool fieldsMode = qApp->CaptionOverlayMossFields();
    m_mossButton->setIcon(m_icons.value(fieldsMode ? "braces" : "rects"));
    m_mossButton->setToolTip(fieldsMode ? tr("Edit the captions in JSON as JSON") : tr("Edit the texts of the captions in JSON"));

    const bool mouseOver = underMouse();
    for(int i = 0; i < m_candidates.size(); i++) {
        const Candidate& c = m_candidates[i];
        const Source& source = m_sources[c.source];
        const bool fields = !source.fields.isEmpty();
        const int first = firstBox(c.source);
        const int k = i - first;
        // the titles are needed for the texts of a JSON, several candidates, or the name of the first one
        const bool titles = fields || boxCount(c.source) > 1 || !m_candidates[first].name->text().isEmpty();
        c.titleRow->setVisible(titles);
        c.box->layout()->setContentsMargins(SECTION_MARGIN, titles ? 0 : 2, SECTION_MARGIN, SECTION_MARGIN);
        // the titles of the texts of a JSON are fixed
        c.name->setReadOnly(fields);
        c.name->setFocusPolicy(fields ? Qt::NoFocus : Qt::ClickFocus);
        c.name->setCursor(fields ? Qt::ArrowCursor : Qt::IBeamCursor);
        c.name->setPlaceholderText(fields ? QString() : tr("Caption %1").arg(k + 1));
        c.name->setToolTip(fields && k < source.fields.size() ? source.fields[k].path
                                  : tr("The name of this caption, saved as a comment on its \"%1\" line").arg(CaptionFile::Separator));
        c.text->setPlaceholderText(fields ? QString() : tr("Empty caption"));
        setStyleProperty(c.box, "first", i == first);
        // (the cursor position is asked only under the mouse: it is slow on X11)
        updateButtons(c.box, mouseOver && c.box->isVisible() && c.box->rect().contains(c.box->mapFromGlobal(QCursor::pos())));
    }
}

void CaptionOverlay::updateButtons(QWidget *box, bool hovered)
{
    const int index = indexOf(box);
    if(index < 0 || m_candidates[index].source < 0)
        return;
    const Candidate& c = m_candidates[index];
    const bool fields = !m_sources[c.source].fields.isEmpty();
    const int first = firstBox(c.source);
    const int count = boxCount(c.source);
    c.up->setVisible(hovered && !fields && index > first);
    c.down->setVisible(hovered && !fields && index < first + count - 1);
    c.copy->setVisible(hovered);
    c.remove->setVisible(hovered && !fields && count > 1);
}

bool CaptionOverlay::shouldShow() const
{
    // only images with a caption file, like the prompt only for images with generation data
    return m_enabled && !m_imagePath.isEmpty() && !m_sources.isEmpty() && m_sources.first().file.imagePath() == m_imagePath;
}

void CaptionOverlay::updateVisibility()
{
    if(shouldShow()) {
        relayout();
        show();
        raise();
    } else {
        // the keys go back to the image
        if(hasEditFocus())
            m_view->setFocus(Qt::OtherFocusReason);
        hide();
        // hidden widgets get no Leave
        m_hoveredBox = nullptr;
    }
    updateLayoutBoxes();
}

QList<CaptionOverlay::MossField> CaptionOverlay::mossFields(const QString &json, MossLayout &layout, QHash<QString, JsonSpan> &spans)
{
    QList<MossField> fields;
    // only the JSON, without natural language around it
    const QString trimmed = json.trimmed();
    if(!trimmed.startsWith('{') || !trimmed.endsWith('}'))
        return fields;
    spans = MossLayout::valueSpans(json);
    if(spans.isEmpty())
        return fields;
    auto add = [&](const QString& title, const QString& path, bool list, int item) {
        const auto it = spans.constFind(path);
        if(it != spans.constEnd() && it->start < json.size() && json.at(it->start) == QChar(list ? '[' : '"'))
            fields << MossField{title, path, list, item, QString()};
    };
    auto addLayout = [&](const MossLayout& moss, const QString& prefix) {
        if(moss.kind == MossLayout::Layout) {
            add(tr("Summary"), prefix + "summary/caption", false, -1);
            add(tr("Meta"), prefix + "summary/meta", true, -1);
            add(tr("Palette"), prefix + "summary/palette", true, -1);
            for(int i = 0; i < moss.items.size(); i++) {
                const QString path = QString("%1items/%2").arg(prefix).arg(i);
                const QString label = moss.items[i].label;
                const QString title = label.isEmpty() ? QString::number(i + 1) : QString("%1 %2").arg(i + 1).arg(label);
                add(title, path + "/caption", false, i);
                add(QString("%1 %2 %3").arg(title, QString(QChar(0x00b7)), tr("written text")), path + "/text", false, i);
            }
        } else if(moss.kind == MossLayout::Caption) {
            add(tr("Long"), prefix + "caption/long", false, -1);
            add(tr("Medium"), prefix + "caption/medium", false, -1);
            add(tr("Short"), prefix + "caption/short", false, -1);
        }
    };
    // a MOSS-Image layout or caption
    layout = MossLayout::parse(json);
    if(layout.isValid()) {
        addLayout(layout, QString());
        return fields;
    }
    // the JSON of a captioner: its captions, and a MOSS-Image layout
    const QList<QPair<QString, QString>> captions = {
        {"caption", tr("Caption")},
        {"caption_short", tr("Short")},
        {"caption_medium", tr("Medium")},
        {"caption_long", tr("Long")},
    };
    for(const auto& caption : captions)
        add(caption.second, caption.first, false, -1);
    for(const QString& key : {QStringLiteral("moss_layout"), QStringLiteral("layout")}) {
        const auto it = spans.constFind(key);
        if(it == spans.constEnd() || json.at(it->start) != '{')
            continue;
        const MossLayout inner = MossLayout::parse(json.mid(it->start, it->end - it->start));
        if(inner.kind != MossLayout::Layout)
            continue;
        layout = inner;
        addLayout(inner, key + '/');
        break;
    }
    return fields;
}

bool CaptionOverlay::fieldTexts(Source &source, const QString &json, QList<CaptionCandidate> &boxes)
{
    MossLayout layout;
    QHash<QString, JsonSpan> spans;
    const QList<MossField> fields = mossFields(json, layout, spans);
    if(fields.isEmpty())
        return false;
    boxes.clear();
    for(const MossField& field : fields) {
        const JsonSpan span = spans.value(field.path);
        // the value is read by QJsonDocument
        const QJsonValue value = QJsonDocument::fromJson(("[" + json.mid(span.start, span.end - span.start) + "]").toUtf8())
                                 .array().at(0);
        QString text;
        if(field.list) {
            QStringList parts;
            for(const QJsonValue& part : value.toArray())
                parts << part.toString();
            text = parts.join(", ");
        } else {
            text = value.toString();
        }
        boxes << CaptionCandidate{field.title, text};
    }
    source.jsonText = json;
    source.layout = layout;
    source.spans = spans;
    source.fields = fields;
    return true;
}

QString CaptionOverlay::mossText(int s) const
{
    const Source& source = m_sources[s];
    // the style of the file: only ASCII with \u escapes (Python), and compact (JavaScript) or with spaces (Python)
    bool ascii = source.jsonText.contains("\\u");
    for(const QChar c : source.jsonText) {
        if(c.unicode() > 0x7f) {
            ascii = false;
            break;
        }
    }
    const QString separator = source.jsonText.contains("\": ") ? ", " : ",";
    QList<QPair<JsonSpan, QString>> replacements;
    const int first = firstBox(s);
    for(int k = 0; k < source.fields.size() && first + k < m_candidates.size(); k++) {
        const MossField& field = source.fields[k];
        const QString text = m_candidates[first + k].text->toPlainText();
        if(text == field.shown || !source.spans.contains(field.path))
            continue;
        QString value;
        if(field.list) {
            QStringList quoted;
            for(const QString& part : text.split(',')) {
                const QString tag = part.trimmed();
                if(!tag.isEmpty())
                    quoted << MossLayout::jsonString(tag, ascii);
            }
            value = "[" + quoted.join(separator) + "]";
        } else {
            value = MossLayout::jsonString(text, ascii);
        }
        replacements << qMakePair(source.spans.value(field.path), value);
    }
    // from the end, so that the other values stay where they are
    std::sort(replacements.begin(), replacements.end(),
              [](const QPair<JsonSpan, QString>& a, const QPair<JsonSpan, QString>& b) { return a.first.start > b.first.start; });
    QString json = source.jsonText;
    for(const auto& replacement : replacements)
        json.replace(replacement.first.start, replacement.first.end - replacement.first.start, replacement.second);
    return json;
}

void CaptionOverlay::toggleMossFields()
{
    const bool focused = hasEditFocus();
    const bool fields = !qApp->CaptionOverlayMossFields();
    // the edited texts of every file, before their boxes change
    QList<QList<CaptionCandidate>> edited;
    for(int s = 0; s < m_sources.size(); s++)
        edited << editedCandidates(s);
    QList<QList<CaptionCandidate>> boxes;
    bool failed = false;
    for(int s = 0; s < m_sources.size(); s++) {
        Source& source = m_sources[s];
        QList<CaptionCandidate> texts;
        const bool single = edited[s].size() == 1 && edited[s].first().name.isEmpty();
        if(fields && source.json && single && fieldTexts(source, edited[s].first().text, texts)) {
            boxes << texts;
            continue;
        }
        // the JSON may have been edited into something else
        failed = failed || (fields && source.json);
        source.jsonText.clear();
        source.spans.clear();
        source.layout = MossLayout();
        source.fields.clear();
        boxes << edited[s];
    }
    qApp->setCaptionOverlayMossFields(fields);
    setBoxes(boxes);
    if(failed)
        emit notify(tr("A caption is no longer JSON that can be edited in its texts"));
    updateState();
    relayout();
    if(focused)
        focusNext(-1, 1);
    updateLayoutBoxes();
}

void CaptionOverlay::toggleFolded(int source)
{
    if(source < 0 || source >= m_sources.size())
        return;
    QStringList folded = qApp->CaptionOverlayFolded();
    const QString suffix = m_sources[source].file.suffix();
    if(folded.contains(suffix))
        folded.removeAll(suffix);
    else
        folded << suffix;
    qApp->setCaptionOverlayFolded(folded);
    arrangeBoxes();
    // the keys go back to the image when the box being edited is folded
    QWidget* focus = QApplication::focusWidget();
    if(focus && isAncestorOf(focus) && !focus->isVisible())
        m_view->setFocus(Qt::OtherFocusReason);
    updateState();
    relayout();
    updateLayoutBoxes();
}

void CaptionOverlay::updateLayoutBoxes()
{
    // the item under the mouse, else the item being edited, else all the boxes while the mouse is over the editor
    int item = -2;
    int layoutSource = -1;
    if(isVisible()) {
        auto itemOf = [this](int index, int& source) {
            if(index < 0 || index >= m_candidates.size() || m_candidates[index].source < 0)
                return -1;
            const int s = m_candidates[index].source;
            const int k = index - firstBox(s);
            if(m_sources[s].layout.kind != MossLayout::Layout || k >= m_sources[s].fields.size())
                return -1;
            source = s;
            return m_sources[s].fields[k].item;
        };
        int focused = -1;
        for(int i = 0; i < m_candidates.size(); i++) {
            if(m_candidates[i].text->hasFocus())
                focused = i;
        }
        int source = -1;
        const int hovered = itemOf(indexOf(m_hoveredBox), source);
        if(hovered >= 0) {
            item = hovered;
            layoutSource = source;
        } else if(itemOf(focused, source) >= 0) {
            item = itemOf(focused, source);
            layoutSource = source;
        } else if(underMouse()) {
            for(int s = 0; s < m_sources.size(); s++) {
                if(!m_sources[s].fields.isEmpty() && m_sources[s].layout.kind == MossLayout::Layout) {
                    item = -1;
                    layoutSource = s;
                    break;
                }
            }
        }
    }
    if(item == -2 && m_boxesItem == -2)
        return;
    m_boxesItem = item;
    emit layoutBoxesChanged(m_imagePath, item >= -1 ? m_sources[layoutSource].layout : MossLayout(), qMax(-1, item));
}

bool CaptionOverlay::hasEditFocus() const
{
    QWidget* focus = QApplication::focusWidget();
    return focus && isAncestorOf(focus);
}

void CaptionOverlay::focusText(int index)
{
    if(index >= 0 && index < m_candidates.size() && !m_candidates[index].box->isHidden())
        m_candidates[index].text->setFocus(Qt::OtherFocusReason);
}

void CaptionOverlay::focusNext(int index, int step)
{
    const int count = int(m_candidates.size());
    for(int i = 1; i <= count; i++) {
        const int next = ((index + step * i) % count + count) % count;
        if(!m_candidates[next].box->isHidden()) {
            focusText(next);
            return;
        }
    }
}

void CaptionOverlay::relayout()
{
    if(m_imagePath.isEmpty() || m_candidates.isEmpty())
        return;
    // installing it again keeps one filter
    m_view->viewport()->installEventFilter(this);
    const QRect bounds = viewArea();
    if(bounds.width() < 40 || bounds.height() < 40)
        return;
    ensurePolished();
    int width = m_customSize.width() > 0 ? m_customSize.width() : OVERLAY_DEFAULT_WIDTH;
    width = qMin(qMax(width, OVERLAY_MIN_WIDTH), bounds.width());
    const int textWidth = qMax(40, width - 2 * (OVERLAY_GRIP + SECTION_MARGIN));

    struct Text {
        QTextEdit* edit;
        int line;
        int preferred;
        int height;
    };
    QList<Text> texts;
    for(const Candidate& c : std::as_const(m_candidates)) {
        // the boxes of folded files are not shown
        if(c.box->isHidden())
            continue;
        CaptionTextEdit* text = static_cast<CaptionTextEdit*>(c.text);
        const CaptionTextEdit::Heights heights = text->contentHeights(textWidth, 1);
        texts << Text{text, heights.line, qMax(heights.line, heights.all), 0};
    }

    // the height of everything but the texts, whose current fixed heights are in the size hint.
    // The nested layouts update their size hints later (LayoutRequest), so they are invalidated here.
    // (The texts are not shrunk to 0 for this: that resized them at once, and they were drawn so under load)
    for(QWidget* child : findChildren<QWidget*>()) {
        if(!child->layout())
            continue;
        child->layout()->invalidate();
        child->updateGeometry();
    }
    layout()->invalidate();
    int chrome = sizeHint().height();
    for(const Text& text : texts)
        chrome -= text.edit->maximumHeight();

    // all the text is shown. Only when it is taller than the view, each text has at least a line
    // and the room is shared by how much each text lacks (the rest scrolls with the wheel and the cursor)
    auto distribute = [&](int available) {
        int used = 0, lack = 0;
        for(Text& text : texts) {
            text.height = qMin(text.preferred, text.line);
            used += text.height;
            lack += text.preferred - text.height;
        }
        int rest = available - used;
        if(rest <= 0 || lack <= 0)
            return;
        for(Text& text : texts) {
            int add = rest >= lack ? text.preferred - text.height : int(qint64(rest) * (text.preferred - text.height) / lack);
            text.height += add;
        }
    };
    int height = chrome;
    for(Text& text : texts) {
        text.height = text.preferred;
        height += text.height;
    }
    if(height > bounds.height()) {
        height = bounds.height();
        distribute(height - chrome);
    }
    for(const Text& text : texts)
        text.edit->setFixedHeight(text.height);

    int x;
    if(m_alignment & Qt::AlignLeft)
        x = bounds.left() + m_offset.x();
    else if(m_alignment & Qt::AlignRight)
        x = bounds.right() + 1 - m_offset.x() - width;
    else
        x = bounds.left() + (bounds.width() - width) / 2 + m_offset.x();
    int y = (m_alignment & Qt::AlignTop) ? bounds.top() + m_offset.y() : bounds.bottom() + 1 - m_offset.y() - height;
    x = qMax(bounds.left(), qMin(x, bounds.right() + 1 - width));
    y = qMax(bounds.top(), qMin(y, bounds.bottom() + 1 - height));
    setGeometry(x, y, width, height);

    // The invalidated layouts would place the children only with the posted LayoutRequest. When the images are
    // turned fast, the editor was painted before it with the new size and the old texts (one squeezed line).
    // So they are laid out now, the parents before their children
    layout()->activate();
    for(QWidget* child : findChildren<QWidget*>()) {
        if(child->layout() && !child->isHidden())
            child->layout()->activate();
    }
}

QRect CaptionOverlay::viewArea() const
{
    // the scroll bars are not covered
    return m_view->viewport()->geometry();
}

Qt::Edges CaptionOverlay::edgesAt(const QPoint &pos) const
{
    Qt::Edges edges;
    if(!rect().contains(pos))
        return edges;
    // the height fits the text, so only the left and right edges resize
    if(pos.x() < OVERLAY_GRIP)
        edges |= Qt::LeftEdge;
    else if(pos.x() >= width() - OVERLAY_GRIP)
        edges |= Qt::RightEdge;
    return edges;
}

void CaptionOverlay::updateEdgeCursor(Qt::Edges edges)
{
    setCursor(edges & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::ArrowCursor);
}

void CaptionOverlay::updateAnchor(const QRect &rect, bool snap)
{
    // the editor stays at the nearest side of the view (or its center) when the window is resized
    const QRect bounds = viewArea();
    const int third = bounds.width() / 3;
    const int center = rect.center().x() - bounds.left();
    Qt::Alignment horizontal;
    int x;
    if(center < third) {
        horizontal = Qt::AlignLeft;
        x = qMax(0, rect.left() - bounds.left());
    } else if(center >= bounds.width() - third) {
        horizontal = Qt::AlignRight;
        x = qMax(0, bounds.right() - rect.right());
    } else {
        horizontal = Qt::AlignHCenter;
        x = rect.left() - (bounds.left() + (bounds.width() - rect.width()) / 2);
        if(snap && qAbs(x) < CENTER_SNAP)
            x = 0;
    }
    const bool top = rect.center().y() < bounds.center().y();
    m_alignment = horizontal | (top ? Qt::AlignTop : Qt::AlignBottom);
    m_offset = QPoint(x, qMax(0, top ? rect.top() - bounds.top() : bounds.bottom() - rect.bottom()));
}

void CaptionOverlay::storeGeometry()
{
    qApp->setCaptionOverlayGeometry(m_customSize, int(m_alignment), m_offset);
}

void CaptionOverlay::resetGeometry()
{
    m_customSize = QSize();
    m_alignment = Qt::AlignLeft | Qt::AlignBottom;
    m_offset = QPoint(OVERLAY_MARGIN, OVERLAY_MARGIN);
    storeGeometry();
    relayout();
}

void CaptionOverlay::setHovered(bool hovered)
{
    // darker under the mouse, so that long text stays readable over bright images
    setProperty("hovered", hovered);
    style()->unpolish(this);
    style()->polish(this);
    update();
}
