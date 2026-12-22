#include "formresult.h"
#include "ui_formresult.h"

#include <QButtonGroup>
#include <QPushButton>

FormResult::FormResult(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::FormResult)
{
    ui->setupUi(this);

    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &FormResult::onAccepted);
    connect(ui->ed_bib, &QSpinBox::textChanged, this, &FormResult::onCheck_bib);

}

FormResult::~FormResult()
{
    delete ui;
}

void FormResult::onCheck_bib(const QString &)
{

}

void FormResult::onAccepted()
{

}
