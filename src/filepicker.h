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
    virtual void openComparison() = 0;
    virtual void openSetup() = 0;
    virtual void openNames() = 0;
    virtual void exportProgram(const QUrl &suggestedUrl) = 0;

signals:
    void namesSelected(const QUrl &url);
    void openSelected(const QUrl &url);
    void comparisonSelected(const QUrl &url);
    void setupSelected(const QUrl &url);
    void exportSelected(const QUrl &url);
    void failed(const QString &message);
};
