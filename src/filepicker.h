// Adapted from omacom/omacut, copyright (c) 2026 David Heinemeier Hansson, MIT.
#pragma once

#include <QList>
#include <QObject>
#include <QUrl>

class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    virtual void openProgram() = 0;
    virtual void exportProgram(const QUrl &suggestedUrl) = 0;

signals:
    void openSelected(const QUrl &url);
    void exportSelected(const QUrl &url);
    void failed(const QString &message);
};
