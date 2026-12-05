// SPDX-License-Identifier: GPL-3.0-or-later
// The rig's moving desktop picture. On a split-eye panel KWin gives a full-screen window one eye's width
// (the 1920x1080 panel is a 960x1080 desktop) and draws it into both eyes, so the window paints one view.
// Every painted frame changes, and it carries the frame's number as four grey blocks (3 bits each, 12 bits)
// so the receiver can tell which frame it decoded in each eye. Each painted frame is logged as
// "NUMBER MONOTONIC_NANOSECONDS"; the receiver logs the same clock. It draws through OpenGL: KWin held a raster
// window's shared-memory buffers while it streamed the panel, and the window stopped after three frames.
#include <QGuiApplication>
#include <QOpenGLWindow>
#include <QPainter>
#include <QImage>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {
long long monotonic() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000000000LL + now.tv_nsec;
}

class Picture : public QOpenGLWindow {
public:
    explicit Picture(FILE *log, const QImage &content = {}, int pan = 0) : log_(log), content_(content), pan_(pan) {}

protected:
    void paintGL() override {
        QPainter painter(this);
        painter.fillRect(QRect(0, 0, width(), height()), QColor(20, 24, 28));
        if (!content_.isNull()) {
            // The measured content, one picture pixel on one view pixel, moved left by PAN pixels a frame and wrapped,
            // so frame N's source is the content shifted by N * PAN (the artifact measure rebuilds it from N).
            const int w = content_.width();
            const int offset = int((qint64(frame_) * pan_) % w);
            painter.drawImage(QPoint(-offset, 0), content_);
            painter.drawImage(QPoint(w - offset, 0), content_);
        } else {
            // A bar that crosses the view in two seconds at 60 Hz, so every frame has new pixels where it passes.
            const int x = (frame_ * width() / 120) % width();
            painter.fillRect(QRect(x, height() / 3, width() / 16, height() / 3), QColor(220, 120, 40));
        }
        // Frame number blocks: block i holds bits 3i..3i+2 as a grey level 0, 36 ... 252.
        const int side = height() / 10;
        for (int i = 0; i < 4; ++i) {
            const int level = ((frame_ >> (3 * i)) & 7) * 36;
            painter.fillRect(QRect(side / 2 + i * side * 3 / 2, side / 2, side, side), QColor(level, level, level));
        }
        painter.end();
        // Flushed every frame: the row ends the picture with a signal.
        std::fprintf(log_, "%d %lld\n", frame_ & 4095, monotonic());
        std::fflush(log_);
        ++frame_;
        update();
    }

private:
    FILE *log_;
    QImage content_;
    int pan_ = 0;
    int frame_ = 0;
};
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    if (argc != 2 && argc != 4) {
        std::fprintf(stderr, "usage: rig-picture PAINT_LOG [CONTENT.png PAN_PIXELS_PER_FRAME]\n");
        return 2;
    }
    FILE *log = std::fopen(argv[1], "w");
    if (!log) {
        std::perror(argv[1]);
        return 1;
    }
    QImage content;
    int pan = 0;
    if (argc == 4) {
        content = QImage(QString::fromLocal8Bit(argv[2])).convertToFormat(QImage::Format_RGB32);
        pan = std::atoi(argv[3]);
        if (content.isNull() || pan < 0) {
            std::fprintf(stderr, "rig-picture: cannot read the content %s or the pan %s\n", argv[2], argv[3]);
            return 2;
        }
        std::fprintf(stderr, "rig-picture: content %s %dx%d, pan %d px a frame\n", argv[2], content.width(), content.height(), pan);
    }
    Picture picture(log, content, pan);
    picture.setTitle(QStringLiteral("is762i rig picture"));
    picture.showFullScreen();
    const int result = app.exec();
    std::fclose(log);
    return result;
}
