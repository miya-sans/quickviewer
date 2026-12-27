#ifndef MOSSLAYOUT_H
#define MOSSLAYOUT_H

#include <QHash>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>

/**
 * @brief The MossItem struct
 * An item of a MOSS-Image layout: a region of the image and its description
 */
struct MossItem
{
    /**
     * @brief label "object", "character" or "text" ("watermark" for the watermarks of a training caption)
     */
    QString label;
    QString caption;
    /**
     * @brief text the exact characters of a "text" item
     */
    QString text;
    QStringList tags;
    QStringList palette;
    /**
     * @brief bbox the four numbers of the box in the order of the layout (empty without a box)
     */
    QList<double> bbox;
};

/**
 * @brief The JsonSpan struct
 * Where a value is in a JSON text: [start, end)
 */
struct JsonSpan
{
    qsizetype start;
    qsizetype end;
};

/**
 * @brief The MossLayout class
 * The JSON prompts and captions of MOSS-Image (https://github.com/OpenMOSS/MOSS-Image/blob/main/USERGUIDE.md):
 * - Layout: "summary" (caption, meta, canvas, palette) and "items" with boxes. Either the compiled form of the model
 *   ("abs_centralized", "yxyx": pixels from the center of the canvas, which is the image) or the editable draft of
 *   the MOSS layout editor ("abs", "xyxy": pixels from the top left, with the "width" and "height" of the canvas)
 * - Caption: a caption for training, "caption" with "long", "medium" and "short", "watermark" boxes
 *   (0-1000 of the image, yxyx) and "borders"
 * The model also takes natural language together with the JSON: it is kept in prefix and suffix
 */
class MossLayout
{
public:
    enum Kind { None, Layout, Caption };

    Kind kind = None;
    QString prefix;
    QString suffix;

    // Layout
    QString caption;
    QStringList meta;
    QString canvas;
    QStringList palette;
    QList<MossItem> items;
    QString coordSpace;
    QString format;
    /**
     * @brief size the canvas of a draft ("width" and "height"), invalid for a compiled layout
     */
    QSize size;

    // Caption (the watermarks are the items)
    QString longCaption;
    QString mediumCaption;
    QString shortCaption;
    QStringList borders;

    bool isValid() const { return kind != None; }
    /**
     * @brief parse reads a prompt or a caption. It is None when it has no MOSS-Image JSON
     */
    static MossLayout parse(const QString& text);
    /**
     * @brief boxRect the box of an item as a fraction of the image (0 to 1, it may be outside), invalid without a box
     * @param imageSize the original size of the image: the canvas of a compiled layout
     */
    QRectF boxRect(int index, const QSizeF& imageSize) const;
    /**
     * @brief toDraft the layout as an editable draft for the import of the MOSS layout editor
     * (https://github.com/moss-image-community/moss-image-layout-editor): the canvas is the image in multiples of 16,
     * and the boxes are put in the canvas
     */
    QString toDraft(const QSize& imageSize) const;

    /**
     * @brief jsonString a JSON string of the value. asciiOnly writes the other characters as \\uXXXX (like Python)
     */
    static QString jsonString(const QString& value, bool asciiOnly = false);
    /**
     * @brief valueSpans where each value of a JSON text is, by its path: "summary/caption", "items/0/bbox", ...
     * The whole text is "". It is empty when the text is not valid JSON
     */
    static QHash<QString, JsonSpan> valueSpans(const QString& json);
};

#endif // MOSSLAYOUT_H
