#pragma once
#include "catalog.h"
#include <QtCore>

namespace bbmission
{
class EditorWindow;
class EditorTools
{
  public:
    explicit EditorTools(EditorWindow &window);
    QJsonArray list() const;
    QJsonObject call(const QString &name, const QJsonObject &arguments);
    static QString instructions();

  private:
    EditorWindow &window_;
    bb::Catalog catalog_;
    QJsonObject overview() const;
    QJsonObject catalog(const QJsonObject &arguments) const;
    QJsonObject inspect(const QJsonObject &arguments) const;
    QJsonObject edit(const QJsonObject &arguments);
};
} // namespace bbmission
