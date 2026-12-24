#include "textrender.h"
#include <QDir>
#include <QFontDatabase>
#include "animation.h"
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QTextBoundaryFinder>
#include <algorithm>

namespace cutora {

namespace {

struct Unit { // the smallest piece that moves on its own: a word or a letter
    QPainterPath path; // relative to the text box
    QRectF box;
    int word = 0;
};
struct WordBox {
    QRectF box;
};
struct Layout {
    QList<Unit> units;
    QList<WordBox> words;
    QSizeF size;
};

double outBack(double t) { const double c = 1.70158, u = t - 1; return 1 + (c + 1) * u * u * u + c * u * u; }

Layout layOut(const TextStyle &t, double px, double maxWidth, bool letters)
{
    QFont font(t.font);
    font.setPixelSize(std::max(1, int(std::lround(px))));
    font.setBold(t.bold);
    font.setItalic(t.italic);
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setStyleStrategy(QFont::PreferAntialias);
    const QFontMetricsF fm(font);
    const double spacing = t.letterSpacing * px, space = fm.horizontalAdvance(' ') + spacing;
    const double lineH = fm.height() * t.lineSpacing;

    struct Piece {
        QStringList glyphs;
        QList<double> x;
        double width = 0;
        int word;
    };
    struct Line {
        QList<Piece> pieces;
        double width = 0;
        bool rtl = false;
    };
    QList<Line> lines;
    int wordIndex = 0;
    const QString text = t.uppercase ? t.text.toUpper() : t.text;
    for (const QString &para : text.split('\n')) {
        Line line;
        line.rtl = para.isRightToLeft();
        for (const QString &w : para.split(' ', Qt::SkipEmptyParts)) {
            Piece p;
            p.word = wordIndex++;
            // Splitting joined scripts such as Arabic into letters would break them.
            const bool split = (letters || spacing != 0) && !w.isRightToLeft();
            if (split) {
                QTextBoundaryFinder f(QTextBoundaryFinder::Grapheme, w);
                for (int a = 0, b = f.toNextBoundary(); b > 0; a = b, b = f.toNextBoundary()) {
                    p.x << fm.horizontalAdvance(w.left(a)) + spacing * p.glyphs.size();
                    p.glyphs << w.mid(a, b - a);
                }
                p.width = fm.horizontalAdvance(w) + spacing * std::max(0, int(p.glyphs.size()) - 1);
            } else {
                p.glyphs << w;
                p.x << 0;
                p.width = fm.horizontalAdvance(w);
            }
            if (!line.pieces.isEmpty() && line.width + space + p.width > maxWidth) {
                lines << line;
                line = Line{};
                line.rtl = para.isRightToLeft();
            }
            line.width += (line.pieces.isEmpty() ? 0 : space) + p.width;
            line.pieces << p;
        }
        lines << line;
    }

    Layout out;
    double width = 0;
    for (const Line &l : lines)
        width = std::max(width, l.width);
    out.size = {width, lineH * (lines.size() - 1) + fm.height()};
    out.words.resize(wordIndex);
    for (int i = 0; i < lines.size(); ++i) {
        const Line &l = lines[i];
        double x = t.align == "left" ? 0 : t.align == "right" ? width - l.width : (width - l.width) / 2;
        const double top = i * lineH, base = top + fm.ascent();
        QList<Piece> order = l.pieces;
        if (l.rtl)
            std::reverse(order.begin(), order.end());
        for (const Piece &p : order) {
            out.words[p.word].box = QRectF(x, top, p.width, fm.height());
            for (int g = 0; g < p.glyphs.size(); ++g) {
                Unit u;
                u.word = p.word;
                u.path.setFillRule(Qt::WindingFill);
                u.path.addText(x + p.x[g], base, font, p.glyphs[g]);
                const double w = g + 1 < p.x.size() ? p.x[g + 1] - p.x[g] : p.width - p.x[g];
                if (t.underline)
                    u.path.addRect(x + p.x[g], base + fm.underlinePos(), w, std::max(1.0, fm.lineWidth()));
                u.box = QRectF(x + p.x[g], top, w, fm.height());
                out.units << u;
            }
            x += p.width + space;
        }
    }
    return out;
}

// Three box blurs are indistinguishable from a Gaussian here and run in constant time.
void blurAlpha(QImage &img, int radius)
{
    if (radius < 1)
        return;
    const int w = img.width(), h = img.height(), r = std::max(1, radius / 2), n = 2 * r + 1;
    std::vector<uchar> line(size_t(std::max(w, h)));
    auto run = [&](uchar *p, int count, qsizetype step) {
        int sum = 0;
        for (int i = 0; i < count; ++i)
            line[i] = p[i * step];
        for (int i = -r; i <= r; ++i)
            sum += i >= 0 && i < count ? line[i] : 0;
        for (int i = 0; i < count; ++i) {
            p[i * step] = uchar(sum / n);
            sum += (i + r + 1 < count ? line[i + r + 1] : 0) - (i - r >= 0 ? line[i - r] : 0);
        }
    };
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y)
            run(img.scanLine(y), w, 1);
        for (int x = 0; x < w; ++x)
            run(img.bits() + x, h, img.bytesPerLine());
    }
}

struct UnitState {
    double dx = 0, dy = 0, scale = 1, rotation = 0, opacity = 1; // offsets in font sizes
    bool plain() const { return dx == 0 && dy == 0 && scale == 1 && rotation == 0; }
};

// Letters and words start one after another; `k` is the progress of the whole.
double staggered(double k, int i, int n, double overlap = 0.35)
{
    if (n <= 1)
        return k;
    const double each = std::max(overlap, 1.0 / n), start = (1 - each) * i / (n - 1);
    return std::clamp((k - start) / each, 0.0, 1.0);
}

void applyUnit(UnitState &s, const QString &type, double k, int unit, int units, int word, int words)
{
    if (type == "typewriter") {
        s.opacity *= unit < k * units + 1e-6 && k > 0 ? 1 : 0;
        return;
    }
    const bool byWord = type.startsWith("words_");
    if (!byWord && !type.startsWith("letters_"))
        return;
    const double p = byWord ? staggered(k, word, words) : staggered(k, unit, units), e = ease(Easing::EaseOut, p), fade = std::min(1.0, p * 2.5);
    s.opacity *= type == "words_fade" ? p : fade;
    if (type == "letters_rise") s.dy += (1 - e) * 0.9;
    else if (type == "words_drop") s.dy -= (1 - e) * 1.0;
    else if (type == "letters_pop" || type == "words_pop") s.scale *= std::max(0.0, outBack(p));
    else if (type == "letters_spin") { s.rotation -= (1 - e) * 120; s.scale *= 0.3 + 0.7 * e; }
}

QColor withOpacity(const QString &c, double o)
{
    QColor q(c);
    q.setAlphaF(float(q.alphaF() * std::clamp(o, 0.0, 1.0)));
    return q;
}

} // namespace

TextPicture TextRenderer::render(const Clip &c, Ticks local, QSize canvas, double pixelScale)
{
    const TextStyle &t = c.text;
    const double px = std::max(2.0, t.size * std::min(canvas.width(), canvas.height())) * pixelScale;
    const auto unitAnim = [](const QString &a) { return a.startsWith("letters_") || a.startsWith("words_") || a == "typewriter"; };
    const bool inU = unitAnim(c.animIn.type), outU = unitAnim(c.animOut.type), loopU = unitAnim(c.animLoop.type);
    const double kIn = inU ? animProgress(c, local, true) : 1, kOut = outU ? animProgress(c, local, false) : 1;
    const double loop = loopU ? toSeconds(local) / std::max(0.05, toSeconds(c.animLoop.duration)) : 0;

    // Which spoken word is current, and how far into it we are.
    int active = -1;
    double inWord = 0;
    if (!t.wordMode.isEmpty())
        for (int i = 0; i < t.words.size(); ++i)
            if (local >= t.words[i].start) {
                active = i;
                inWord = std::clamp(double(local - t.words[i].start) / double(std::max<Ticks>(1, t.words[i].end - t.words[i].start)), 0.0, 1.0);
            }
    const double fill = t.wordMode == "karaoke" ? inWord : 0;
    const double pop = t.wordMode == "highlight" || t.wordMode == "box" ? std::min(1.0, active >= 0 ? toSeconds(local - t.words[active].start) / 0.12 : 1.0) : 1;

    size_t key = qHashMulti(0, t.text, t.font, t.size, t.bold, t.italic, t.underline, t.uppercase, t.color, t.color2, t.strokeWidth, t.strokeColor,
                            t.shadowOpacity, t.shadowDistance, t.shadowBlur, t.shadowAngle, t.shadowColor);
    key = qHashMulti(key, t.glow, t.glowColor, t.bgOpacity, t.bgRadius, t.bgPadding, t.bgColor, t.letterSpacing, t.lineSpacing, t.align, t.maxWidth, t.wordMode, t.highlightColor);
    key = qHashMulti(key, canvas.width(), canvas.height(), pixelScale, kIn, kOut, loop, active, fill, pop, c.animIn.type, c.animOut.type, c.animLoop.type);
    if (auto it = m_last.constFind(c.id); it != m_last.constEnd() && it->first == key)
        return it->second;

    const bool letters = c.animIn.type.startsWith("letters_") || c.animOut.type.startsWith("letters_") || loopU || c.animIn.type == "typewriter" || c.animOut.type == "typewriter";
    const Layout lay = layOut(t, px, std::max(px, t.maxWidth * canvas.width() * pixelScale), letters);
    const double stroke = t.strokeWidth * px;
    const double pad = std::ceil(stroke + px * (0.15 + t.glow * 0.6 + (t.bgOpacity > 0 ? t.bgPadding : 0))
                                 + (t.shadowOpacity > 0 ? px * (t.shadowDistance + t.shadowBlur * 2) : 0) + (inU || outU || loopU ? px * 1.1 : 0) + (t.wordMode == "box" ? px * 0.25 : 0));
    const QSize size(std::clamp(int(std::ceil(lay.size.width() + 2 * pad)), 1, 8192), std::clamp(int(std::ceil(lay.size.height() + 2 * pad)), 1, 8192));

    // Final place of every letter or word.
    const int n = lay.units.size(), words = lay.words.size();
    QList<QPainterPath> paths(n);
    QList<double> alpha(n);
    for (int i = 0; i < n; ++i) {
        const Unit &u = lay.units[i];
        UnitState s;
        if (inU)
            applyUnit(s, c.animIn.type, kIn, i, n, u.word, words);
        if (outU)
            applyUnit(s, c.animOut.type, kOut, i, n, u.word, words);
        if (c.animLoop.type == "letters_wave")
            s.dy += 0.14 * std::sin((loop - i * 0.09) * 2 * M_PI);
        else if (c.animLoop.type == "letters_jump")
            s.dy -= 0.35 * std::pow(std::max(0.0, std::sin((loop - double(i) / std::max(n, 1)) * 2 * M_PI)), 6);
        if (!t.wordMode.isEmpty() && t.words.size()) {
            if (t.wordMode == "reveal" && u.word > active)
                s.opacity = 0;
            if (u.word == active && (t.wordMode == "highlight" || t.wordMode == "reveal"))
                s.scale *= 1 + 0.08 * std::sin(std::min(1.0, pop) * M_PI);
        }
        alpha[i] = s.opacity;
        QTransform m = QTransform::fromTranslate(pad, pad);
        if (!s.plain()) {
            const QPointF o = u.box.center();
            m.translate(o.x() + s.dx * px, o.y() + s.dy * px);
            m.rotate(s.rotation);
            m.scale(s.scale, s.scale);
            m.translate(-o.x(), -o.y());
        }
        paths[i] = m.map(u.path);
    }

    QImage img(size, QImage::Format_RGBA8888_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const double shown = n == 0 || *std::max_element(alpha.begin(), alpha.end()) > 0 ? 1 : 0;

    if (t.bgOpacity > 0 && n) {
        const double e = t.bgPadding * px;
        p.setBrush(withOpacity(t.bgColor, t.bgOpacity * shown));
        const QRectF r = QRectF(QPointF(pad, pad), lay.size).adjusted(-e, -e * 0.55, e, e * 0.55);
        const double rad = t.bgRadius * std::min(r.height(), px * 1.6);
        p.drawRoundedRect(r, rad, rad);
    }
    if (t.wordMode == "box" && active >= 0 && active < words) {
        p.setBrush(QColor(t.highlightColor));
        const double g = px * 0.14 * (0.4 + 0.6 * pop);
        p.drawRoundedRect(lay.words[active].box.translated(pad, pad).adjusted(-g, -g * 0.2, g, g * 0.2), px * 0.16, px * 0.16);
    }

    const auto outline = [&](QPainter &q, double width) {
        QPen pen(q.brush(), width * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        q.setPen(pen);
    };
    // Shadow and glow are the blurred silhouette of the text.
    const auto silhouette = [&](double grow, int blur, const QColor &color, QPointF offset, double strength) {
        QImage a(size, QImage::Format_Alpha8);
        a.fill(0);
        QPainter q(&a);
        q.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < n; ++i) {
            q.setBrush(QColor(0, 0, 0, int(255 * alpha[i])));
            grow > 0 ? outline(q, grow) : q.setPen(Qt::NoPen);
            q.drawPath(paths[i]);
        }
        q.end();
        blurAlpha(a, blur);
        QImage tint(size, QImage::Format_ARGB32_Premultiplied);
        tint.fill(color);
        tint.setAlphaChannel(a);
        for (double s = strength; s > 0; s -= 1) {
            p.setOpacity(std::min(1.0, s));
            p.drawImage(offset, tint);
        }
        p.setOpacity(1);
    };
    if (t.shadowOpacity > 0) {
        const double a = t.shadowAngle * M_PI / 180;
        silhouette(stroke, int(t.shadowBlur * px), QColor(t.shadowColor), QPointF(std::cos(a), std::sin(a)) * t.shadowDistance * px, t.shadowOpacity);
    }
    if (t.glow > 0)
        silhouette(stroke + px * 0.03, int(px * (0.1 + 0.35 * t.glow)), QColor(t.glowColor), {}, 0.8 + t.glow * 1.6);

    if (stroke > 0)
        for (int i = 0; i < n; ++i) {
            p.setBrush(withOpacity(t.strokeColor, alpha[i]));
            outline(p, stroke);
            p.drawPath(paths[i]);
        }
    p.setPen(Qt::NoPen);
    for (int i = 0; i < n; ++i) {
        const Unit &u = lay.units[i];
        const bool spoken = u.word == active;
        QBrush b;
        if (!t.color2.isEmpty()) {
            QLinearGradient g(0, pad, 0, pad + lay.size.height());
            g.setColorAt(0.1, withOpacity(t.color, alpha[i]));
            g.setColorAt(0.9, withOpacity(t.color2, alpha[i]));
            b = g;
        } else {
            b = withOpacity(t.color, alpha[i]);
        }
        if (spoken && (t.wordMode == "highlight" || t.wordMode == "reveal"))
            b = withOpacity(t.highlightColor, alpha[i]);
        p.setBrush(b);
        p.drawPath(paths[i]);
        if (t.wordMode == "karaoke" && u.word <= active) {
            const QRectF w = lay.words[u.word].box.translated(pad, pad);
            p.save();
            p.setClipRect(QRectF(0, 0, u.word < active ? size.width() : w.left() + w.width() * fill, size.height()));
            p.setBrush(withOpacity(t.highlightColor, alpha[i]));
            p.drawPath(paths[i]);
            p.restore();
        }
    }
    p.end();

    TextPicture out;
    out.picture = Picture::fromImage(img);
    out.size = QSizeF(size) / pixelScale;
    out.textBox = lay.size / pixelScale;
    if (m_last.size() > 64)
        m_last.clear();
    m_last.insert(c.id, {key, out});
    return out;
}

static QStringList s_families;

void registerFonts(const QString &extraDir)
{
    const auto add = [](const QString &file) {
        for (const QString &f : QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(file)))
            if (!s_families.contains(f))
                s_families.append(f);
    };
    s_families.clear();
    for (const QString &dir : {QStringLiteral(":/cutora/fonts"), extraDir})
        if (!dir.isEmpty())
            for (const QFileInfo &f : QDir(dir).entryInfoList(QDir::Files, QDir::Name))
                add(f.filePath());
    s_families.sort(Qt::CaseInsensitive);
}
QStringList bundledFamilies() { return s_families; }

} // namespace cutora
