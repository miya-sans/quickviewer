#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <cmath>
#include <utility>

#include "mosslayout.h"

namespace {

/**
 * @brief strings an array of strings (or one string) of the JSON
 */
QStringList strings(const QJsonValue& value)
{
    QStringList list;
    if(value.isString()) {
        if(!value.toString().isEmpty())
            list << value.toString();
        return list;
    }
    for(const QJsonValue& element : value.toArray()) {
        if(element.isString() && !element.toString().isEmpty())
            list << element.toString();
    }
    return list;
}

QList<double> numbers(const QJsonValue& value)
{
    QList<double> list;
    const QJsonArray array = value.toArray();
    for(const QJsonValue& element : array) {
        if(!element.isDouble())
            return QList<double>();
        list << element.toDouble();
    }
    return list.size() == 4 ? list : QList<double>();
}

QString numberText(double value)
{
    if(value == std::floor(value) && std::fabs(value) < 1e15)
        return QString::number(qint64(value));
    return QString::number(value, 'g', 12);
}

QString stringArray(const QStringList& list)
{
    QStringList quoted;
    for(const QString& value : list)
        quoted << MossLayout::jsonString(value);
    return QString("[%1]").arg(quoted.join(", "));
}

/**
 * @brief The JsonSpanScanner class
 * Finds where each value of a JSON text is, so that a value can be replaced without changing the rest of the text
 * (QJsonDocument does not keep the order of the keys nor the spaces)
 */
class JsonSpanScanner
{
public:
    explicit JsonSpanScanner(const QString& text) : m_text(text), m_pos(0) {}
    bool scan(QHash<QString, JsonSpan>& spans)
    {
        if(!value(QString(), spans, 0))
            return false;
        skipSpaces();
        return m_pos == m_text.size();
    }

private:
    void skipSpaces()
    {
        while(m_pos < m_text.size()) {
            const ushort c = m_text.at(m_pos).unicode();
            if(c != ' ' && c != '\t' && c != '\n' && c != '\r')
                return;
            m_pos++;
        }
    }
    bool expect(QChar c)
    {
        skipSpaces();
        if(m_pos >= m_text.size() || m_text.at(m_pos) != c)
            return false;
        m_pos++;
        return true;
    }
    bool string(QString* result)
    {
        if(m_pos >= m_text.size() || m_text.at(m_pos) != '"')
            return false;
        m_pos++;
        QString decoded;
        while(m_pos < m_text.size()) {
            const QChar c = m_text.at(m_pos++);
            if(c == '"') {
                if(result)
                    *result = decoded;
                return true;
            }
            if(c != '\\') {
                decoded += c;
                continue;
            }
            if(m_pos >= m_text.size())
                return false;
            const QChar escaped = m_text.at(m_pos++);
            switch(escaped.unicode()) {
            case '"': decoded += '"'; break;
            case '\\': decoded += '\\'; break;
            case '/': decoded += '/'; break;
            case 'b': decoded += '\b'; break;
            case 'f': decoded += '\f'; break;
            case 'n': decoded += '\n'; break;
            case 'r': decoded += '\r'; break;
            case 't': decoded += '\t'; break;
            case 'u': {
                if(m_pos + 4 > m_text.size())
                    return false;
                bool ok = false;
                const ushort code = m_text.mid(m_pos, 4).toUShort(&ok, 16);
                if(!ok)
                    return false;
                decoded += QChar(code);
                m_pos += 4;
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }
    bool value(const QString& path, QHash<QString, JsonSpan>& spans, int depth)
    {
        skipSpaces();
        if(m_pos >= m_text.size() || depth > 64)
            return false;
        const qsizetype start = m_pos;
        const QChar c = m_text.at(m_pos);
        auto child = [&path](const QString& key) { return path.isEmpty() ? key : path + '/' + key; };
        if(c == '{') {
            m_pos++;
            skipSpaces();
            if(m_pos < m_text.size() && m_text.at(m_pos) == '}') {
                m_pos++;
            } else {
                for(;;) {
                    skipSpaces();
                    QString key;
                    if(!string(&key) || !expect(':') || !value(child(key), spans, depth + 1))
                        return false;
                    if(expect(','))
                        continue;
                    if(!expect('}'))
                        return false;
                    break;
                }
            }
        } else if(c == '[') {
            m_pos++;
            skipSpaces();
            if(m_pos < m_text.size() && m_text.at(m_pos) == ']') {
                m_pos++;
            } else {
                for(int index = 0;; index++) {
                    if(!value(child(QString::number(index)), spans, depth + 1))
                        return false;
                    if(expect(','))
                        continue;
                    if(!expect(']'))
                        return false;
                    break;
                }
            }
        } else if(c == '"') {
            if(!string(nullptr))
                return false;
        } else {
            // a number, true, false or null
            static const QString ends = QStringLiteral(",}] \t\n\r");
            while(m_pos < m_text.size() && !ends.contains(m_text.at(m_pos)))
                m_pos++;
            if(m_pos == start)
                return false;
        }
        spans.insert(path, JsonSpan{start, m_pos});
        return true;
    }

    const QString& m_text;
    qsizetype m_pos;
};

} // namespace

MossLayout MossLayout::parse(const QString &text)
{
    MossLayout layout;
    const qsizetype open = text.indexOf('{');
    const qsizetype close = text.lastIndexOf('}');
    if(open < 0 || close < open)
        return layout;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(text.mid(open, close - open + 1).toUtf8(), &error);
    if(error.error != QJsonParseError::NoError || !document.isObject())
        return layout;
    const QJsonObject root = document.object();
    layout.prefix = text.left(open).trimmed();
    layout.suffix = text.mid(close + 1).trimmed();

    const QJsonValue summaryValue = root.value("summary");
    const QJsonValue itemsValue = root.value("items");
    if(summaryValue.isObject() || itemsValue.isArray()) {
        const QJsonObject summary = summaryValue.toObject();
        layout.caption = summary.value("caption").toString();
        layout.meta = strings(summary.value("meta"));
        layout.canvas = summary.value("canvas").toString();
        layout.palette = strings(summary.value("palette"));
        // every element, so that items[i] is "items/i" of the JSON
        for(const QJsonValue& value : itemsValue.toArray()) {
            const QJsonObject object = value.toObject();
            MossItem item;
            item.label = object.value("label").toString();
            item.caption = object.value("caption").toString();
            item.text = object.value("text").toString();
            item.tags = strings(object.value("tags"));
            item.palette = strings(object.value("palette"));
            item.bbox = numbers(object.value("bbox"));
            layout.items << item;
        }
        if(layout.caption.isEmpty() && layout.items.isEmpty())
            return MossLayout();
        const int width = root.value("width").toInt();
        const int height = root.value("height").toInt();
        if(width > 0 && height > 0)
            layout.size = QSize(width, height);
        // the compiled form of the model by default, the draft has the size of its canvas
        layout.coordSpace = root.value("bbox_coord_space").toString(layout.size.isValid() ? "abs" : "abs_centralized");
        layout.format = root.value("bbox_format").toString(layout.size.isValid() ? "xyxy" : "yxyx");
        layout.kind = Layout;
        return layout;
    }

    const QJsonValue captionValue = root.value("caption");
    if(captionValue.isObject()) {
        const QJsonObject caption = captionValue.toObject();
        layout.longCaption = caption.value("long").toString();
        layout.mediumCaption = caption.value("medium").toString();
        layout.shortCaption = caption.value("short").toString();
        if(layout.longCaption.isEmpty() && layout.mediumCaption.isEmpty() && layout.shortCaption.isEmpty())
            return MossLayout();
        for(const QJsonValue& value : root.value("watermark").toArray()) {
            const QJsonObject object = value.toObject();
            MossItem item;
            item.label = "watermark";
            item.caption = object.value("label").toString();
            item.bbox = numbers(object.value("box_2d"));
            layout.items << item;
        }
        layout.borders = strings(root.value("borders"));
        layout.coordSpace = "norm_1000";
        layout.format = "yxyx";
        layout.kind = Caption;
        return layout;
    }
    return MossLayout();
}

QRectF MossLayout::boxRect(int index, const QSizeF &imageSize) const
{
    if(index < 0 || index >= items.size())
        return QRectF();
    const QList<double>& b = items[index].bbox;
    if(b.size() != 4)
        return QRectF();
    const bool yx = format.compare("xyxy", Qt::CaseInsensitive) != 0;
    QRectF rect = QRectF(QPointF(yx ? b[1] : b[0], yx ? b[0] : b[1]), QPointF(yx ? b[3] : b[2], yx ? b[2] : b[3])).normalized();
    if(coordSpace == "norm_1000")
        return QRectF(rect.x() / 1000, rect.y() / 1000, rect.width() / 1000, rect.height() / 1000);
    const QSizeF canvasSize = size.isValid() ? QSizeF(size) : imageSize;
    if(canvasSize.width() <= 0 || canvasSize.height() <= 0)
        return QRectF();
    if(coordSpace == "abs_centralized")
        rect.translate(std::floor(canvasSize.width() / 2), std::floor(canvasSize.height() / 2));
    else if(coordSpace != "abs")
        return QRectF();
    return QRectF(rect.x() / canvasSize.width(), rect.y() / canvasSize.height(),
                  rect.width() / canvasSize.width(), rect.height() / canvasSize.height());
}

QString MossLayout::toDraft(const QSize &imageSize) const
{
    if(kind != Layout)
        return QString();
    const QSize source = size.isValid() ? size : imageSize;
    if(source.isEmpty())
        return QString();
    // the layout editor takes multiples of 16. The compiled boxes keep their distance from the center,
    // so that the draft compiles to the same prompt
    const int width = qMax(16, qRound(source.width() / 16.0) * 16);
    const int height = qMax(16, qRound(source.height() / 16.0) * 16);
    const bool yx = format.compare("xyxy", Qt::CaseInsensitive) != 0;
    const bool centered = coordSpace == "abs_centralized";
    if(!centered && coordSpace != "abs")
        return QString();

    QStringList lines;
    lines << "{";
    lines << QString("  \"width\": %1,").arg(width);
    lines << QString("  \"height\": %1,").arg(height);
    lines << "  \"bbox_coord_space\": \"abs\",";
    lines << "  \"bbox_format\": \"xyxy\",";
    lines << "  \"summary\": {";
    QStringList summary;
    if(!meta.isEmpty())
        summary << QString("    \"meta\": %1").arg(stringArray(meta));
    if(!canvas.isEmpty())
        summary << QString("    \"canvas\": %1").arg(jsonString(canvas));
    if(!palette.isEmpty())
        summary << QString("    \"palette\": %1").arg(stringArray(palette));
    // the natural language given with the JSON is the caption when the summary has none
    summary << QString("    \"caption\": %1").arg(jsonString(caption.isEmpty() ? prefix : caption));
    lines << summary.join(",\n");
    lines << "  },";
    lines << "  \"items\": [";
    QStringList objects;
    for(const MossItem& item : items) {
        if(item.bbox.size() != 4)
            continue;
        const QList<double>& b = item.bbox;
        double x1 = yx ? b[1] : b[0], y1 = yx ? b[0] : b[1], x2 = yx ? b[3] : b[2], y2 = yx ? b[2] : b[3];
        if(x1 > x2)
            std::swap(x1, x2);
        if(y1 > y2)
            std::swap(y1, y2);
        if(centered) {
            x1 += width / 2;
            x2 += width / 2;
            y1 += height / 2;
            y2 += height / 2;
        }
        // in the canvas, like the editor requires
        x1 = qBound(0.0, x1, double(width));
        x2 = qBound(0.0, x2, double(width));
        y1 = qBound(0.0, y1, double(height));
        y2 = qBound(0.0, y2, double(height));
        if(x2 - x1 < 1 || y2 - y1 < 1)
            continue;
        QStringList fields;
        fields << QString("      \"label\": %1").arg(jsonString(item.label));
        fields << QString("      \"caption\": %1").arg(jsonString(item.caption));
        if(!item.text.isEmpty())
            fields << QString("      \"text\": %1").arg(jsonString(item.text));
        if(!item.tags.isEmpty())
            fields << QString("      \"tags\": %1").arg(stringArray(item.tags));
        if(!item.palette.isEmpty())
            fields << QString("      \"palette\": %1").arg(stringArray(item.palette));
        fields << QString("      \"bbox\": [%1, %2, %3, %4]")
                  .arg(numberText(x1), numberText(y1), numberText(x2), numberText(y2));
        objects << QString("    {\n%1\n    }").arg(fields.join(",\n"));
    }
    if(!objects.isEmpty())
        lines << objects.join(",\n");
    lines << "  ]";
    lines << "}";
    return lines.join('\n');
}

QString MossLayout::jsonString(const QString &value, bool asciiOnly)
{
    QString result;
    result.reserve(value.size() + 2);
    result += '"';
    for(const QChar c : value) {
        const ushort code = c.unicode();
        switch(code) {
        case '"': result += QLatin1String("\\\""); break;
        case '\\': result += QLatin1String("\\\\"); break;
        case '\n': result += QLatin1String("\\n"); break;
        case '\r': result += QLatin1String("\\r"); break;
        case '\t': result += QLatin1String("\\t"); break;
        case '\b': result += QLatin1String("\\b"); break;
        case '\f': result += QLatin1String("\\f"); break;
        default:
            if(code < 0x20 || (asciiOnly && code > 0x7f))
                result += QString("\\u%1").arg(code, 4, 16, QChar('0'));
            else
                result += c;
        }
    }
    result += '"';
    return result;
}

QHash<QString, JsonSpan> MossLayout::valueSpans(const QString &json)
{
    QHash<QString, JsonSpan> spans;
    JsonSpanScanner scanner(json);
    if(!scanner.scan(spans))
        spans.clear();
    return spans;
}
