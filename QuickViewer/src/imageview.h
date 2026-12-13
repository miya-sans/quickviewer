#ifndef IMAGEVIEW_H
#define IMAGEVIEW_H

#include <QtCore>
#include <QtWidgets>

#include "volumemanager.h"
#include "exifdialog.h"
#include "models/pagemanager.h"
#include "models/shadermanager.h"
#include "models/pagecontent.h"

class SavedPoint : public QPoint
{
public:
    void start(QPoint ptStart) {
        m_ptStart = ptStart;
        m_ptSaved = QPoint(x(),y());
    }
    void step(QPoint ptStep) {
//        qDebug("before: pt:(%d,%d) step:(%d,%d) start:(%d,%d)",
//               x(),y(),
//               ptStep.x(),ptStep.y(),
//               m_ptStart.x(),m_ptStart.y() );
        setX(m_ptSaved.x() + ptStep.x() - m_ptStart.x());
        setY(m_ptSaved.y() + ptStep.y() - m_ptStart.y());
//        qDebug("after:  pt:(%d,%d)", x(),y());
    }
    QPoint pt() const { return QPoint(x(), y()); }
    void reset() { setX(0);setY(0);}

private:
    QPoint m_ptStart;
    QPoint m_ptSaved;
};

/**
 * @brief The ImageView class
 * It provides to show 1 or 2 images once, using OpenGL.
 * It is made on QGraphicView, each images is used as QGraphicsItem
 */
class ImageView : public QGraphicsView, public PageContentProtocol
{
    Q_OBJECT
public:
    enum RendererType { Native, OpenGL, Image };
    explicit ImageView(QWidget *parent = Q_NULLPTR);
    void setRenderer(RendererType type = Native);
    void setPageManager(PageManager* manager);
    Qt::AnchorPoint hoverState() const { return m_hoverState; }
    void skipRisizeEvent(bool skipped) { m_skipResizeEvent = skipped; }
    bool isSlideShow() const { return m_slideshowTimer != nullptr; }
    void toggleSlideShow();
    bool isFullscreen() { return m_isFullScreen; }
    void setWillFullscreen(bool fullscreen) { m_isFullScreen = fullscreen; }
    void resetBackgroundColor();
    void setSceneRectMode(bool scrolled, const QRect& sceneRect);
    void scrollOnLoupeMode();
    void scrollOnZoomMode();
    bool isScrollMode() { return m_scrollMode; }
    QVector<PageContent>* pages() override {return &m_pages; }
    void updateViewportOffset(QPointF moved);
    void updateViewportFactors(qreal currentScale, qreal currentRotate);
    void commitViewportFactors();
    void resetViewportFactors();
    ImageRetouch brightness() { return m_retouchParams; }
    qreal currentPixelRatio() { return m_lastScreenPixelRatio; }
    void setCursor(const QCursor& cursor);
    /**
     * @brief isFreePan the images were dragged with the left button (like PureRef): they are placed freely,
     * also beyond the edges of the view, the mouse no longer pans them, and zooming keeps them where they are.
     * Double-clicking, another image, F (Fit to window) and M (Fitting) put them back
     */
    bool isFreePan() const { return m_freePan; }
    /**
     * @brief scrollBy scrolls the view by (dx, dy) viewport pixels (the arrow keys); the images dragged freely move instead
     */
    void scrollBy(int dx, int dy);
    /**
     * @brief setLayoutBoxes shows the boxes of a MOSS-Image layout over an image (hidden for an invalid layout).
     * The prompt and the caption editor each set their own boxes, and the ones set last are shown
     * @param source 0 for the prompt, 1 for the caption editor
     * @param imagePath the image of the layout: its path in the volume or its full path
     * @param highlighted the item drawn brighter with its name, -1 for none
     */
    void setLayoutBoxes(int source, const QString& imagePath, const MossLayout& layout, int highlighted);

signals:
    /**
     * @brief anchorHovered a signal when the mouse moved to one of 4 edges on this widget
     */
    void anchorHovered(Qt::AnchorPoint anchor) const;
//    void pageChanged() const;

    void fittingChanged(qvEnums::FitMode mode) const;
    void scrollModeChanged(bool scrolling) const;
    void zoomingChanged() const;
    void slideShowStarted() const;
    void slideShowStopped() const;

protected:
//    void paintEvent( QPaintEvent *event );
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
//    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;

public slots:
    void on_volumeChanged_triggered(QString path);
    bool on_addImage_triggered(ImageContent image, bool pageNext);
    void on_clearImages_triggered();
    void readyForPaint();

    // Navigation
    void on_nextPage_triggered();
    void on_prevPage_triggered();
    void onActionNextPageOrVolume_triggered();
    void onActionPrevPageOrVolume_triggered();
    void on_fastForwardPage_triggered();
    void on_fastBackwardPage_triggered();
    void on_firstPage_triggered();
    void on_lastPage_triggered();
    void on_nextOnlyOnePage_triggered();
    void on_prevOnlyOnePage_triggered();
    void on_rotatePage_triggered();
    void on_showSubfolders_triggered(bool enable);

    // SlideShow
    void on_slideShowChanging_triggered();

    // Volume
    void on_nextVolume_triggered();
    void on_prevVolume_triggered();

    // View
    void on_fitting_triggered(bool maximized);
    void on_fitToWindow_triggered(bool enable);
    void on_fitToWidth_triggered(bool enable);
    void on_dualView_triggered(bool viewdual);
    void on_rightSideBook_triggered(bool rightSideBook);
    void on_wideImageAsOneView_triggered(bool wideImage);
    void on_firstImageAsOneView_triggered(bool firstImage);
    void on_dontEnlargeSmallImagesOnFitting(bool enable);
    void onActionSeparatePagesWhenWideImage_triggered(bool enable);
    void onActionLoupe_triggered(bool enable);
    void onActionScrollWithCursorWhenZooming_triggered(bool enable);
    void onActionShowFullscreenSignage_triggered(bool enable);
    void onActionHideMouseCursorInFullscreen_triggered(bool enable);

    void on_scaleUp_triggered();
    void on_scaleDown_triggered();
    /**
     * @brief zoomByWheel zooms finely by the rotation of the mouse wheel (angleDelta 120 is one notch),
     * keeping the point under the cursor (anchor in the viewport) in place
     */
    void zoomByWheel(int angleDelta, bool zoomIn, const QPoint& anchor = QPoint(-1, -1));
    void on_openFiler_triggered();
    void on_copyPage_triggered();
    void on_copyFile_triggered();
    void on_copyPath_triggered();

    // Retouch
    void onBrightness_valueChanged(ImageRetouch params);

private:
    qreal getZoomScale();
    /**
     * @brief zoomBy multiplies the displayed scale (the fitted scale when fitting is on), and turns off fitting.
     * The scale stops at 100% when a step passes it, or ends within snapRange of it
     */
    void zoomBy(qreal factor, qreal snapRange, const QPoint& anchor = QPoint(-1, -1));
    /**
     * @brief pagesRect the rectangle of the images in the scene
     */
    QRectF pagesRect() const;
    QPointF viewportCenter() const { return QPointF(viewport()->width() / 2.0, viewport()->height() / 2.0); }

    // Free panning: the left button drags the images anywhere in the view
    /**
     * @brief startDragPending remembers a press of the left button on the images, a drag starts when the mouse moves a few pixels
     */
    void startDragPending(QMouseEvent* event);
    /**
     * @brief enterFreePan starts free panning where the images are now. false without images
     */
    bool enterFreePan();
    /**
     * @brief leaveFreePan stops free panning, the next layout places the images like before the drag. It does not repaint
     */
    void leaveFreePan();
    /**
     * @brief applyFreePan scrolls the view so that the center of the images is m_freeOffset from the center of the viewport
     */
    void applyFreePan();
    /**
     * @brief freePanKey identifies the images shown (paths and halves of wide images): another image leaves free panning
     */
    QString freePanKey() const;
    /**
     * @brief updateSignages shows the path and the page number of each page at the top of the view on fullscreen
     * ('Show texts on Fullscreen')
     */
    void updateSignages();

    RendererType m_renderer;
    QVector<PageContent> m_pages;

    SavedPoint m_ptLeftTop;
    QGraphicsScene* m_scene;
    Qt::AnchorPoint m_hoverState;
    // rotation of each image by its file name, so that it stays when images are added to the folder
    QHash<QString, int> m_pageRotations;
    /**
     * @brief m_zoomAnchor the point of the viewport that stays in place while zooming, (-1, -1) for the center.
     * The manual zoom itself is QVApplication::ZoomScale(), remembered for the next files and the next start
     */
    QPoint m_zoomAnchor;
    QFont m_font;
    QCursor m_loupeCursor;
    /**
     * @brief m_signages the texts of updateSignages() for the first and the second page.
     * They are widgets over the viewport, so zooming and scrolling the images do not move them
     */
    QLabel* m_signages[2];

    PageManager* m_pageManager;
    ShaderManager m_effectManager;
    QTimer* m_slideshowTimer;

    // rotate or scale with touchEvents
    qreal m_beginScaleFactor;
    qreal m_beginRotateFactor;
    qreal m_loupeFactor;

    int m_readyStack;
    qreal m_beforeScale;
    qreal m_lastScreenPixelRatio;

    bool m_isMouseDown;
    bool m_wideImage;
    bool m_skipResizeEvent;
    bool m_isFullScreen;
    bool m_scrollMode;
    bool m_pageBacking;
    bool m_loupeEnable;

    // Loupe
    QPoint m_loupeBasePos;
    QRect m_sceneRect;
    QPoint m_scrollBaseValues;

    // Brightness
    ImageRetouch m_retouchParams;

    // Free panning
    bool m_freePan = false;
    bool m_dragPending = false;
    bool m_dragging = false;
    /**
     * @brief m_afterFreePan the first layout after free panning places the images like without it
     */
    bool m_afterFreePan = false;
    /**
     * @brief m_freeOffset the center of the images minus the center of the viewport, in viewport pixels
     */
    QPointF m_freeOffset;
    QPointF m_dragStartOffset;
    QPointF m_dragStartPos;
    QString m_freePanKey;

    // The boxes of a MOSS-Image layout (setLayoutBoxes)
    struct LayoutBoxes {
        QString imagePath;
        MossLayout layout;
        int highlighted = -1;
    };
    LayoutBoxes m_layoutBoxes[2];
    // the source shown, -1 for none
    int m_layoutBoxesSource = -1;
};



#endif // IMAGEVIEW_H
