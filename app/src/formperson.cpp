#include "formperson.h"
#include "ui_formperson.h"

#include <QTime>
#include <QStringListModel>
#include <QButtonGroup>
#include <QPushButton>

FormPerson::FormPerson(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::FormPerson)
{
    ui->setupUi(this);

    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &FormPerson::onAccepted);
    connect(ui->ed_cardNum, &QSpinBox::textChanged, this, &FormPerson::onCheck_numCard);

}

FormPerson::~FormPerson()
{
    delete ui;
}

void FormPerson::onCheck_numCard(const QString &text)
{
    Q_UNUSED(text);
    //qDebug() << "on_check_numCard_textChanged ok";
    // int card = text.toInt();
    // if ( (card==0)||(ptrSEvent->isCardNumFree(card)) )
    // {
    //     ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(true);
    //     ui->lb_check_cardNum->setText(text + " - доступен");
    // } else {
    //     ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);
    //     ui->lb_check_cardNum->setText(text + " - занят " + ptrSEvent->getPersonInfoFromCardNum(card));
    // }
}

void FormPerson::onAccepted()
{

}

void FormPerson::update_organization()
{

}

void FormPerson::update_group()
{

}
