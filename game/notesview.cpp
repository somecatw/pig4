#include "notesview.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QShowEvent>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

NotesView::NotesView(const QString &filePath, QWidget *parent)
    : OverlayContent(parent)
    , m_path(filePath)
{
    setObjectName(QStringLiteral("notesView"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "QWidget#notesView { background: transparent; }"
        "QFrame#notesCard {"
        "  background-color: rgba(6, 6, 8, 235);"
        "  border: 1.5px solid #e6e6e6;"
        "}"
        "QLabel#notesTitle { color: #f1f1f3; font-size: 20px; font-weight: 600;"
        "  background: transparent; }"
        "QLabel#notesHint { color: #7a7a84; font-size: 12px;"
        "  background: transparent; }"
        "QToolButton#notesClose {"
        "  background: transparent; color: #f0f0f0;"
        "  border: 1.5px solid #e6e6e6; font-size: 16px; font-weight: 600; }"
        "QToolButton#notesClose:hover { background-color: rgba(255, 255, 255, 35); }"
        "QPlainTextEdit#notesEditor {"
        "  background: #141419; color: #e8e8ec;"
        "  border: 1px solid #2c2c34; border-radius: 4px;"
        "  padding: 8px; selection-background-color: #3a5a3a; }"));

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addStretch(1);
    auto *row = new QHBoxLayout();
    row->addStretch(1);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("notesCard"));
    card->setFixedSize(468, 548);

    auto *root = new QVBoxLayout(card);
    root->setContentsMargins(18, 12, 12, 14);
    root->setSpacing(8);

    auto *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(10);
    auto *title = new QLabel(QStringLiteral("笔记"), card);
    title->setObjectName(QStringLiteral("notesTitle"));
    header->addWidget(title, 0, Qt::AlignVCenter);
    auto *hint = new QLabel(QStringLiteral("自动保存"), card);
    hint->setObjectName(QStringLiteral("notesHint"));
    header->addWidget(hint, 0, Qt::AlignVCenter);
    header->addStretch(1);

    auto *closeButton = new QToolButton(card);
    closeButton->setObjectName(QStringLiteral("notesClose"));
    closeButton->setText(QStringLiteral("✕"));
    closeButton->setFixedSize(28, 28);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked,
            this, &OverlayContent::closeRequested);
    header->addWidget(closeButton, 0, Qt::AlignVCenter);
    root->addLayout(header);

    m_editor = new QPlainTextEdit(card);
    m_editor->setObjectName(QStringLiteral("notesEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setPlaceholderText(QStringLiteral("记下线索、密码、还没想通的地方……"));
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(15);
    m_editor->setFont(font);
    root->addWidget(m_editor, 1);
    setFocusProxy(m_editor);

    row->addWidget(card, 0);
    row->addStretch(1);
    outer->addLayout(row);
    outer->addStretch(1);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(500);
    connect(m_saveTimer, &QTimer::timeout, this, [this] { saveNow(); });
    connect(m_editor, &QPlainTextEdit::textChanged, this, [this] {
        if (m_loaded)
            m_saveTimer->start();
    });

    load();
}

NotesView::~NotesView()
{
    saveNow();
}

void NotesView::load()
{
    QFile file(m_path);
    if (file.open(QIODevice::ReadOnly))
        m_editor->setPlainText(QString::fromUtf8(file.readAll()));
    m_loaded = true;
    m_editor->document()->setModified(false);
}

void NotesView::saveNow()
{
    if (!m_loaded || !m_editor->document()->isModified())
        return;
    if (m_saveTimer != nullptr)
        m_saveTimer->stop();

    const QFileInfo info(m_path);
    if (!QDir().mkpath(info.absolutePath())) {
        qWarning() << "notes: cannot create directory" << info.absolutePath();
        return;
    }

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "notes: cannot write" << m_path;
        return;
    }
    const QByteArray bytes = m_editor->toPlainText().toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        qWarning() << "notes: save failed" << m_path;
        return;
    }
    m_editor->document()->setModified(false);
}

void NotesView::overlayDeactivated()
{
    saveNow();
}

void NotesView::showEvent(QShowEvent *evt)
{
    QWidget::showEvent(evt);
    if (m_editor != nullptr)
        m_editor->setFocus();
}
