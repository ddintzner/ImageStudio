/*
 *  SPDX-FileCopyrightText: 2013 Sven Langkamp <sven.langkamp@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */



#ifndef KIS_OPERATION_UI_WIDGET_FACTORY_H
#define KIS_OPERATION_UI_WIDGET_FACTORY_H

#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <klocalizedstring.h>

#include "kis_operation_ui_factory.h"
#include "operations/kis_operation_ui_widget.h"
#include "KisViewManager.h"


/**
 *  Factory to get operation configurations from QWidget based operation widgets
 *  T has to be a KisOperationUIWidget
 */
template <class T> class KisOperationUIWidgetFactory : public KisOperationUIFactory
{

public:
    KisOperationUIWidgetFactory(const QString &id)
        : KisOperationUIFactory(id)
        , m_configuration(nullptr)
    {
    }
    
    ~KisOperationUIWidgetFactory() override
    {
    }

    /**
    *  Reimplemented. Show a dialog the widget specify as T
    *  @param view the view
    *  @param configuration the configuration to the operation
    *  @returns true if the configuration could be constructed (not canceled)
    */
    bool fetchConfiguration(KisViewManager* view, KisOperationConfigurationSP configuration) override {
        // ImageStudio: PS layout, settings left, OK / Cancel stacked on the right
        QDialog * dialog = new QDialog(view->mainWindowAsQWidget());
        Q_CHECK_PTR(dialog);

        T* configWidget = new T(dialog, view, m_configuration ? m_configuration : configuration);
        dialog->setWindowTitle(configWidget->caption());
        QHBoxLayout *root = new QHBoxLayout(dialog);
        root->setContentsMargins(12, 12, 12, 12);
        root->setSpacing(18);
        root->addWidget(configWidget, 1);
        QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                         Qt::Vertical, dialog);
        for (QAbstractButton *b : buttons->buttons()) b->setMinimumWidth(80);
        buttons->button(QDialogButtonBox::Ok)->setDefault(true);
        QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
        root->addWidget(buttons, 0, Qt::AlignTop);
        dialog->setSizeGripEnabled(false);
        dialog->layout()->setSizeConstraint(QLayout::SetFixedSize);
        bool success = false;
        if (dialog->exec() == QDialog::Accepted) {
            configWidget->getConfiguration(configuration);
            m_configuration = configuration;
            success = true;
        }
        delete dialog;

        return success;
    }

private:
    KisOperationConfigurationSP m_configuration;
};

#endif // KIS_OPERATION_UI_WIDGET_FACTORY_H
