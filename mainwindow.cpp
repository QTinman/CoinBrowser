#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include "coinfilterdialog.h"
#include "settingsdialog.h"
#include "stocksdialog.h"
#include "stocks.h"
#include <QFile>
#include <QTextStream>
#include <QSet>
#include <QTimer>
#include <QString>
#include <QIODevice>

#include <QSqlRecord>

#include <cmath>
#include <QMessageBox>
#include <QGuiApplication>
#include <QScreen>
#include <QEventLoop>
#include <QAbstractButton>
#include <QPushButton>


QProcess process;
QString crypt="BTC";
QString exchange,dbfile="coinhistory.db",dbtable="";
QDateTime timeroff;
QSqlDatabase db;
QTimer *timer;
int colums=11,coin_from=1,coin_to=1,addsec=1800,cycles=0;
QString appgroup="coinbrowser";
double from1h=-2,to1h=5,from24h=0,to24h=100,from7d=-2,to7d=100,btc_price=58338,markedcap_percent,volume_percent_min,volume_percent_max,price_change_from,price_change_to,volum_min,pricemin,pricemax;
bool change_1h,change_24h,change_7d,volume,marked_cap,use_volume,show_only_blacklisted,change_price,create_db=false,pricefilter,volume_min_check ,timeupdatedb=false;


// How a moment is written, everywhere it is shown. The machine's own
// convention decides the order, and a two-digit year is widened to four so an
// old table cannot be mistaken for a recent one.
static QString localStamp(const QDateTime &dt)
{
    QString fmt = QLocale::system().dateTimeFormat(QLocale::ShortFormat);
    if (!fmt.contains("yyyy")) fmt.replace("yy", "yyyy");
    return QLocale::system().toString(dt.toLocalTime(), fmt);
}

static QDateTime stampOf(const QString &iso)
{
    QDateTime dt = QDateTime::fromString(iso, Qt::ISODateWithMs);
    if (!dt.isValid()) dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt;
}

// Prices are formatted to about five significant digits rather than a fixed
// three decimals. Three is fine for BTC at 82191.6 and destroys everything
// priced in BTC: XRP at 0.0000158 rounded to "0.000", SOL at 0.00127 to
// "0.001". Trailing zeros are trimmed so 0.029 does not read 0.0290000.
static QString formatPrice(double p)
{
    if (!(p > 0)) return "0";
    int decimals = 5 - int(std::floor(std::log10(p)));
    decimals = qBound(2, decimals, 12);
    QString t = QString::number(p, 'f', decimals);
    if (t.contains('.')) {
        while (t.endsWith('0')) t.chop(1);
        if (t.endsWith('.')) t.chop(1);
    }
    return t;
}

int stakedBalance(int stored)
{
    if (stored > 0) return stored;
    QSqlQuery held(db);
    int rows = 0;
    // A missing table means a simulator never used, which is exactly the case
    // that wants staking - exec fails, rows stays 0, and 1000 comes back.
    if (held.exec("SELECT COUNT(*) FROM \"cryptoInvest\"") && held.next())
        rows = held.value(0).toInt();
    return rows == 0 ? 1000 : stored;
}

QJsonArray MainWindow::ReadJson(const QString &path)
{
    QFile file( path );
    QJsonArray jsonArray;
    if( file.open( QIODevice::ReadOnly ) )
    {
        QByteArray bytes = file.readAll();
        file.close();

        QJsonParseError parserError;
        QJsonDocument cryptolist = QJsonDocument::fromJson(bytes, &parserError);
        //qDebug() << parserError.errorString();

        QJsonObject jsonObject = cryptolist.object();
        jsonArray = jsonObject["data"].toArray();
        // Clamping the range to the data must not look like the user moving
        // the spinbox: valueChanged now triggers a reload, and a reload is
        // what called this, so an unblocked setValue here recurses forever.
        if ((ui->cointo->value() == 0 || coin_to == 0) || coin_to > jsonArray.count()) {
            QSignalBlocker block(ui->cointo);
            ui->cointo->setValue(jsonArray.count());
        }
        //qDebug() << "Number of cryptocurrencies " << jsonArray.count();

    }
    return jsonArray;
}



MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    //calc_profit();
    timer = new QTimer(this);
    manager = new QNetworkAccessManager(this);
    // Connected here, not after the first initializemodel() call below. That
    // call can now ask the exchange for prices, and a reply that arrives with
    // nothing connected to it is simply lost - leaving the window empty with
    // no way to notice why.
    connect(manager, SIGNAL(finished(QNetworkReply*)), this, SLOT(replyFinished(QNetworkReply*)));
    bool autoupdatejson=loadsettings("autoupdatejson").toBool();
    int autojsonmin=loadsettings("autojsonmin").toInt();
    if (autojsonmin == 0) autojsonmin=60;
    //qDebug() << autojsonmin << " " << autoupdatejson << " " << timer->interval() << " " << timer->isActive() << " " << timer->isSingleShot() << " " << timer->interval();
    if (!timer->isActive()) {
        connect(timer, SIGNAL(timeout()), this, SLOT(reload_model()));
        if (autoupdatejson) timer->start(autojsonmin*60000);
    }
    QTime ct=QTime::currentTime().addMSecs(timer->remainingTime());
    timeroff=QDateTime::currentDateTime().addMSecs(timer->remainingTime());
    //qDebug() << autojsonmin << " " << autoupdatejson << " " << timer->interval() << " " << timer->isActive() << " " << timer->isSingleShot() << " " << ct.toString();
    restoreWindowGeometry();
    change_1h = loadsettings("change_1h").toBool();
    change_24h = loadsettings("change_24h").toBool();
    change_7d = loadsettings("change_7d").toBool();
    change_price = loadsettings("change_price").toBool();
    pricefilter = loadsettings("pricefilter").toBool();
    marked_cap = loadsettings("marked_cap").toBool();
    use_volume = loadsettings("use_volume").toBool();
    show_only_blacklisted = loadsettings("show_only_blacklisted").toBool();

    from1h = loadsettings("from1h").toDouble();
    to1h = loadsettings("to1h").toDouble();
    from24h = loadsettings("from24h").toDouble();
    to24h = loadsettings("to24h").toDouble();
    from7d = loadsettings("from7d").toDouble();
    to7d = loadsettings("to7d").toDouble();
    price_change_from = loadsettings("price_change_from").toDouble();
    price_change_to = loadsettings("price_change_to").toDouble();
    pricemin = loadsettings("pricemin").toDouble();
    pricemax = loadsettings("pricemax").toDouble();
    // No saved range is a first start: show every coin. Before, an unset "to"
    // read as 0, the spinbox's minimum turned that into 1, and closing the
    // program saved the 1 - so a new install showed one coin from then on.
    coin_from = qMax(1, loadsettings("coinfrom").toInt());
    coin_to = loadsettings("cointo").toInt();
    if (coin_to < coin_from) coin_to = ui->cointo->maximum();   // clamped to the data once it is read
    ui->cointo->setValue(coin_to);
    ui->coinfrom->setValue(coin_from);
    // Nothing was connected to these, so changing the range did nothing until
    // something else happened to reload the model. keyboardTracking(false)
    // means a typed number arrives once, on Enter or focus out, instead of
    // reloading after every digit - typing "20" would otherwise reload for 2
    // and again for 20.
    ui->cointo->setKeyboardTracking(false);
    ui->coinfrom->setKeyboardTracking(false);
    markedcap_percent = loadsettings("markedcap_percent").toDouble();
    volume_percent_min = loadsettings("volume_percent_min").toDouble();
    volume_percent_max = loadsettings("volume_percent_max").toDouble();
    volum_min  = loadsettings("volum_min").toDouble();
    volume_min_check  = loadsettings("volum_min_check").toBool();
    // FTX collapsed in November 2022 and Bittrex wound down after it; both
    // are gone, so neither can be selected any more. Every name left here
    // has a price source in fetchFromExchange.
    QStringList exchanges={"Binance","Kraken","Kucoin","GateIO"};
    QString pwd = QDir::currentPath();
    QString json_path = loadsettings("json_path").toString();
    if (json_path == "") savesettings("json_path",pwd);
    QString cryptolistwrite = loadsettings("cryptolistwrite").toString();
    if (cryptolistwrite == "") savesettings("cryptolistwrite",pwd);
    QString cryptolistread = loadsettings("cryptolistread").toString();
    if (cryptolistread == "") savesettings("cryptolistread",pwd);
    QString reportPath = loadsettings("reportpath").toString();
    if (reportPath == "") savesettings("reportpath",pwd);
    for ( const auto& i : exchanges  ) {
      QString stake = loadsettings(i.toLower()+"_stake").toString();
      if (stake == "") {
          savesettings(i.toLower()+"_stake","USDT");
          savesettings(i.toLower()+"_stake_coin_price",1);
      }
    }
    QStringList cryptolist = loadsettings("cryptolist").toStringList();
    if (cryptolist.isEmpty()) {
        cryptolist = {"BTC","ETH","USDT"};
        savesettings("cryptolist",cryptolist);
    }
    ui->filter->setChecked(true);
    ui->comboBox->clear();
    ui->comboBox->addItems(exchanges);
    exchange = ui->comboBox->currentText();
    crypt = loadsettings(exchange.toLower()+"_stake").toString();
    dbfile="coinhistory.db";
    btc_price = loadsettings("stake_coin_price").toDouble();
    db = QSqlDatabase::addDatabase("QSQLITE"); //db start config
    //qDebug() << "db just configured";
    db.setDatabaseName(dbfile);
    if (!db.open()) {
         qDebug() << db.lastError();
    }
    // Write-ahead logging, and only sync at checkpoints rather than on every
    // commit. Costs nothing here - the database is a local cache that can be
    // rebuilt from the exchange at any time - and takes a large bite out of
    // the time an update spends waiting on the disk.
    {
        QSqlQuery pragma(db);
        pragma.exec("PRAGMA journal_mode=WAL");
        pragma.exec("PRAGMA synchronous=NORMAL");
    }
    tableage();
    ui->tables->setCurrentIndex(0);
    dbtable=ui->tables->currentData().toString();
    if (dbtable=="") createdb();
    sqlmodel = new QSqlTableModel(this,db);
    initializeModel(sqlmodel);

    ui->messages->setText("");
    this->setWindowTitle("Cryptocurrency tool for Freqtrade, active stake coin "+crypt);


    QStringList modellist = initializemodel();
    //QModelIndex index;

    model = new QStandardItemModel(modellist.length()/colums,colums,this);
    // Connected after model exists, because reload_model writes into it.
    connect(ui->cointo, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [=](int){ reload_model(); });
    connect(ui->coinfrom, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [=](int){ reload_model(); });
    connect(ui->search,SIGNAL(textEdited(const QString &)),this,SLOT(searchmodel(const QString&)));
    reload_model();

    // The simulator needs a list of coins, which until now meant pressing the
    // write-to-file button and then pointing Settings at whatever it produced.
    // If no file is configured, point at the one that button writes and write
    // it, so the simulator has something to open on a first run.
    if (loadsettings("cryptoInvestFile").toString().isEmpty()) {
        const QString f = pairFilePath();
        if (QFile::exists(f) || writePairFile(f)) savesettings("cryptoInvestFile",f);
    }

    model->setHeaderData(0, Qt::Horizontal, "Rank", Qt::DisplayRole);
    model->setHeaderData(1, Qt::Horizontal, "Symbol", Qt::DisplayRole);
    model->setHeaderData(2, Qt::Horizontal, "Name", Qt::DisplayRole);
    model->setHeaderData(3, Qt::Horizontal, "Price "+crypt, Qt::DisplayRole);
    model->setHeaderData(4, Qt::Horizontal, "DB +/- %", Qt::DisplayRole);
    model->setHeaderData(5, Qt::Horizontal, "Volume", Qt::DisplayRole);
    model->setHeaderData(6, Qt::Horizontal, "1h change", Qt::DisplayRole);
    model->setHeaderData(7, Qt::Horizontal, "24h change", Qt::DisplayRole);
    model->setHeaderData(8, Qt::Horizontal, "7d change", Qt::DisplayRole);
    model->setHeaderData(9, Qt::Horizontal, "DB rank move", Qt::DisplayRole);
    model->setHeaderData(10, Qt::Horizontal, "db/json time", Qt::DisplayRole);
    connect(ui->comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [=](int index){ combo_refresh(index); });
    ui->tableView->setModel(model);
    ui->tableView->setSortingEnabled(true);

    ui->tableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tableView->sortByColumn(0,Qt::AscendingOrder);

}

MainWindow::~MainWindow()
{
    db.close();

    savesettings("position",this->geometry());
    savesettings("cointo",coin_to);
    savesettings("coinfrom",coin_from);
    savesettings("change_1h",change_1h);
    savesettings("change_24h",change_24h);
    savesettings("change_7d",change_7d);
    savesettings("change_price",change_price);
    savesettings("pricefilter",pricefilter);

    savesettings("marked_cap",marked_cap);
    savesettings("use_volume",use_volume);
    savesettings("show_only_blacklisted",show_only_blacklisted);

    savesettings("from1h",from1h);
    savesettings("to1h",to1h);
    savesettings("from24h",from24h);
    savesettings("to24h",to24h);
    savesettings("from7d",from7d);
    savesettings("to7d",to7d);
    savesettings("price_change_from",price_change_from);
    savesettings("price_change_to",price_change_to);
    savesettings("pricemin",pricemin);
    savesettings("pricemax",pricemax);

    savesettings("markedcap_percent",markedcap_percent);
    savesettings("volume_percent_min",volume_percent_min);
    savesettings("volume_percent_max",volume_percent_max);
    savesettings("volum_min",volum_min);
    savesettings("volum_min_check",volume_min_check);
    delete ui;
}

QVariant MainWindow::loadsettings(QString settings)
{
    QVariant returnvar;
    QSettings appsettings("QTinman",appgroup);
    appsettings.beginGroup(appgroup);
    returnvar = appsettings.value(settings);
    appsettings.endGroup();
    return returnvar;
}

void MainWindow::savesettings(QString settings, QVariant attr)
{
    QSettings appsettings("QTinman",appgroup);
    appsettings.beginGroup(appgroup);
    appsettings.setValue(settings,QVariant::fromValue(attr));
    appsettings.endGroup();
}

void MainWindow::initializeModel(QSqlTableModel *sqlmodel)
{
    sqlmodel->setTable(dbtable);
    sqlmodel->setEditStrategy(QSqlTableModel::OnManualSubmit);
    sqlmodel->select();
}

void MainWindow::tableage()
{
    int tableage = loadsettings("tableage").toInt();
    if (tableage == 0) tableage = 999;
    ui->tables->clear();
    QStringList recent;
    QDateTime cdt = QDateTime::currentDateTime();
    QDate cd = QDate::currentDate();
    // One parser. This used to pick the name apart itself, assuming the old
    // four-number layout, so a name carrying a year would have been read as
    // nonsense and the table hidden or kept on the strength of it.
    for ( const auto& i : db.tables()  ) if (i.contains(crypt+"_")) {
        const QDateTime made = tableMade(i);
        if (!made.isValid() || cdt.addSecs(-(tableage*3600)) < made) recent << i;
    }
    // Newest first, so index 0 is the most recent snapshot. It used to be the
    // oldest, which is what every comparison column was measured against.
    std::sort(recent.begin(), recent.end(), [this](const QString &a, const QString &b){
        return tableMade(a) > tableMade(b);
    });
    for (const QString &i : recent) ui->tables->addItem(tableLabel(i), i);
    ui->tables->setCurrentIndex(0);
}

// When a table was made, read out of its own name.
//
// New names carry the year: <stake>_<d>?<m>?<yyyy>_<h>?<min>. Older ones do
// not, and for those the year has to be guessed - this year, or last year if
// that would date the table in the future. The guess is right for anything
// under a year old and silently wrong beyond that, which is why new tables
// now say it outright.
QDateTime MainWindow::tableMade(const QString &table)
{
    static const QRegularExpression withYear(R"(^[^_]+_(\d+)\D(\d+)\D(\d{4})_(\d+)\D(\d+)$)");
    static const QRegularExpression noYear(R"(^[^_]+_(\d+)\D(\d+)_(\d+)\D(\d+)$)");

    QRegularExpressionMatch m = withYear.match(table);
    if (m.hasMatch()) {
        const QDate d(m.captured(3).toInt(), m.captured(2).toInt(), m.captured(1).toInt());
        if (!d.isValid()) return QDateTime();
        return QDateTime(d, QTime(m.captured(4).toInt(), m.captured(5).toInt()));
    }

    m = noYear.match(table);
    if (!m.hasMatch()) return QDateTime();
    const QDate d(QDate::currentDate().year(), m.captured(2).toInt(), m.captured(1).toInt());
    if (!d.isValid()) return QDateTime();
    QDateTime made(d, QTime(m.captured(3).toInt(), m.captured(4).toInt()));
    if (made > QDateTime::currentDateTime().addDays(1))
        made = QDateTime(d.addYears(-1), made.time());
    return made;
}

QString MainWindow::tableLabel(const QString &table)
{
    // The creation time, not the time inside the rows. Those differ - a reload
    // writes a new table from a json fetched earlier - and labelling by the
    // data gave two tables the same caption, with no way to tell them apart.
    const QDateTime made = tableMade(table);
    QString label = made.isValid() ? localStamp(made) : table;
    // An empty table is the one thing a date cannot explain. These are left
    // over from a run that created a table and then wrote nothing to it.
    QSqlQuery q(db);
    if (!(q.exec("SELECT 1 FROM \""+table+"\" LIMIT 1") && q.next()))
        label += "  (empty)";
    return label;
}

void MainWindow::createdb()
{
    QDate cd = QDate::currentDate();
    QTime ct = QTime::currentTime();
    // The year is part of the name now, so nothing has to guess it later.
    // Day and month stay zero-padded and in that order, and the separator
    // is the same non-breaking hyphen these names have always used - it is
    // what lets them go into SQL unquoted.
    dbtable=crypt+"_"+QString::number(cd.day()).rightJustified(2,'0')+"‑"
           +QString::number(cd.month()).rightJustified(2,'0')+"‑"
           +QString::number(cd.year())
           +"_"+QString::number(ct.hour()).rightJustified(2,'0')+"‑"
           +QString::number(ct.minute()).rightJustified(2,'0');
    // Created now, so it is labelled now - the table is still empty, and
    // tableLabel would find no row to read a time from.
    ui->tables->addItem(localStamp(QDateTime::currentDateTime()), dbtable);
    QString createTables = "create table "+dbtable+"(id integer primary key, "
          "symbol varchar(7), "
          "name varchar(30), "
          "price real, "
          "volume_24h real, "
          "percent_change_1h real, "
          "percent_change_24h real, "
          "percent_change_7d real, "
          "market_cap real, "
          "last_updated varchar(25))";
    qDebug() << "Creating database, please wait...";
    QSqlQuery qry(db);
    if (!qry.exec(createTables)) ui->label->setText("Error "+qry.lastError().text());
    // Coins are looked up by name, never by id. Without this the lookup is a
    // full table scan.
    qry.exec("CREATE INDEX IF NOT EXISTS \"idx_"+dbtable+"_name\" ON \""+dbtable+"\"(name)");
    qry.finish();
    create_db=true;
}

// The exchange's public pair list, written as the table freqtrade list-pairs
// prints, so readpairs() reads both the same way and a file made by Freqtrade
// later simply replaces this one. Waits for the answer (20 s at most): it runs
// once, on a first start, before there is anything to show.
QString MainWindow::fetchRawPairs(const QString &filename)
{
    const QString ex = exchange.toLower();
    QUrl url;
    if (ex == "binance")      url = QUrl("https://api.binance.com/api/v3/exchangeInfo");
    else if (ex == "kucoin")  url = QUrl("https://api.kucoin.com/api/v2/symbols");
    else if (ex == "gateio")  url = QUrl("https://api.gateio.ws/api/v4/spot/currency_pairs");
    else if (ex == "kraken")  url = QUrl("https://api.kraken.com/0/public/AssetPairs");
    else return "no pair source for " + exchange;

    // Its own manager: the main one hands every reply to replyFinished().
    QNetworkAccessManager net;
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    // Binance's list is 18 MB once unpacked; Qt refuses replies that unpack
    // that much ("Decompression failed") unless told this one is expected.
    request.setDecompressedSafetyCheckThreshold(-1);
    QNetworkReply *reply = net.get(request);
    const QString what = "Fetching the pair list from " + exchange;
    startBusy(what);
    connect(reply, &QNetworkReply::downloadProgress, this, [this, what](qint64 got, qint64) {
        busyText = what + QString(" (%1 MB)").arg(got / 1048576.0, 0, 'f', 1);
    });
    QEventLoop wait;
    QTimer::singleShot(20000, &wait, &QEventLoop::quit);
    connect(reply, &QNetworkReply::finished, &wait, &QEventLoop::quit);
    wait.exec();
    stopBusy();
    if (!reply->isFinished()) {
        reply->abort();
        reply->deleteLater();
        return "no answer within 20 seconds";
    }
    if (reply->error() != QNetworkReply::NoError) {
        const QString why = reply->errorString();
        reply->deleteLater();
        return why;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    reply->deleteLater();

    struct Pair { QString symbol, base, quote; };
    QList<Pair> list;
    if (ex == "binance") {
        for (const QJsonValue &v : doc.object().value("symbols").toArray()) {
            const QJsonObject s = v.toObject();
            if (s.value("status").toString() == "TRADING")
                list.append({ s.value("symbol").toString(), s.value("baseAsset").toString(), s.value("quoteAsset").toString() });
        }
    } else if (ex == "kucoin") {
        for (const QJsonValue &v : doc.object().value("data").toArray()) {
            const QJsonObject s = v.toObject();
            if (s.value("enableTrading").toBool())
                list.append({ s.value("symbol").toString(), s.value("baseCurrency").toString(), s.value("quoteCurrency").toString() });
        }
    } else if (ex == "gateio") {
        for (const QJsonValue &v : doc.array()) {
            const QJsonObject s = v.toObject();
            if (s.value("trade_status").toString() == "tradable")
                list.append({ s.value("id").toString(), s.value("base").toString(), s.value("quote").toString() });
        }
    } else if (ex == "kraken") {
        // Kraken's own names for two coins; Freqtrade (through ccxt) uses the common ones.
        auto common = [](QString c) { return c == "XBT" ? QString("BTC") : c == "XDG" ? QString("DOGE") : c; };
        const QJsonObject result = doc.object().value("result").toObject();
        for (auto it = result.begin(); it != result.end(); ++it) {
            const QJsonObject s = it.value().toObject();
            const QStringList ws = s.value("wsname").toString().split('/');
            if (ws.size() == 2 && s.value("status").toString("online") == "online")
                list.append({ it.key(), common(ws[0]), common(ws[1]) });
        }
    }
    if (list.isEmpty())
        return "the answer listed no pairs";

    QFile out(filename);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return "cannot write " + filename;
    QTextStream ts(&out);
    ts << "Pairs on " << exchange << ", fetched by CoinBrowser on "
       << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")
       << " (freqtrade list-pairs writes the same table)\n";
    for (const Pair &p : list)
        ts << QString("| %1 | %2 | %3 | %4 |     True |\n")
                  .arg(p.symbol, 14).arg(p.base + "/" + p.quote, 15).arg(p.base, 10).arg(p.quote, 8);
    return QString();
}

// Shown while data is on its way: the message pulses with dots and the
// pointer says the program is busy, so a first start that downloads for
// several seconds does not look frozen. busyText may change while it runs.
void MainWindow::startBusy(const QString &text)
{
    busyText = text;
    if (!busyTimer) {
        busyTimer = new QTimer(this);
        connect(busyTimer, &QTimer::timeout, this, [this] {
            busyStep = (busyStep + 1) % 4;
            const QString dots[] = { "", " ●", " ● ●", " ● ● ●" };
            ui->messages->setText(busyText + dots[busyStep]);
        });
    }
    if (!busyTimer->isActive()) {
        QGuiApplication::setOverrideCursor(Qt::BusyCursor);
        busyTimer->start(350);
    }
    ui->messages->setText(busyText);
    ui->messages->show();
}

void MainWindow::stopBusy()
{
    if (busyTimer && busyTimer->isActive()) {
        busyTimer->stop();
        QGuiApplication::restoreOverrideCursor();
    }
}

// The saved window position, unless there is none yet (a first start, where
// it used to open as a sliver) or it no longer fits a connected screen.
void MainWindow::restoreWindowGeometry()
{
    const QRect saved = loadsettings("position").toRect();
    const QScreen *screen = saved.isValid() ? QGuiApplication::screenAt(saved.center()) : nullptr;
    if (screen && saved.width() >= 600 && saved.height() >= 400) {
        setGeometry(saved);
        return;
    }
    const QRect avail = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
    const QSize size(qMin(1280, avail.width() - 40), qMin(760, avail.height() - 40));
    resize(size);
    move(avail.center() - QPoint(size.width() / 2, size.height() / 2));
}

QStringList MainWindow::readpairs()
{
    QFile filein;
    QStringList pairs;

    // Convert blacklist to QSet for O(1) lookups
    QSet<QString> blacklist = {"SUSD", "USD", "EUR", "USDC", "BUSD", "GBP", "BNB", "TUSD", "UST"};

    QSettings appsettings("QTinman", appgroup);
    appsettings.beginGroup(appgroup);
    QStringList blacklistList = appsettings.value(exchange.toLower()+"_blacklist").toStringList();
    QSet<QString> blacklist_exchange(blacklistList.begin(), blacklistList.end());
    appsettings.endGroup();

    QStringList bittrexList = loadsettings("bittrex_blacklist").toStringList();
    QSet<QString> bittrex_blacklist(bittrexList.begin(), bittrexList.end());

    QString cryptolistread = loadsettings("cryptolistread").toString();
    QString filename = cryptolistread + "/raw_" + exchange.toLower() + ".txt";

    filein.setFileName(filename);
    QString fetchError;
    if (!filein.exists()) {
        // No pair list yet, typically the first start: fetch it from the
        // exchange rather than leave the window empty until Freqtrade is run.
        fetchError = fetchRawPairs(filename);
    }
    if (!filein.open(QIODevice::ReadOnly)) {
        ui->messages->setText(filename + " not found and could not be fetched from " + exchange
                              + (fetchError.isEmpty() ? QString() : " (" + fetchError + ")")
                              + ". Check the connection, or create it with freqtrade list-pairs --exchange "
                              + exchange.toLower() + " > raw_" + exchange.toLower() + ".txt");
        return pairs;
    }

    QTextStream in(&filein);
    int added = 0;

    while (!in.atEnd())
    {
        QString content = in.readLine();

        // Find the first "/" after position 10
        int middle = content.indexOf("/", 10);
        if (middle == -1) continue; // Skip invalid lines

        int start = content.lastIndexOf(" ", middle);
        int end = content.indexOf(" ", middle);

        if (start == -1 || end == -1) continue; // Invalid format

        QStringView par1 = QStringView(content).mid(start + 1, middle - start - 1);
        QStringView par2 = QStringView(content).mid(middle + 1, end - middle - 1);

        // Check blacklists using QSet for fast lookups
        if (blacklist.contains(par1.toString()) || blacklist_exchange.contains(par1.toString()) || crypt == par1)
            continue;

        if (crypt == par2) {
            pairs.append(par1.toString());  // Convert QStringView to QString
            added++;
        }
    }

    filein.close();
    ui->messages->setText("Pairs found for " + exchange + " " + QString::number(added));

    return pairs;
}



QStringList MainWindow::initializemodel()
{
        stopBusy();   // the data has arrived; a new fetch below starts its own
        bool weekplus=false,dayplus=false,hourplus=false,volumeok=false,inrank=false,marked_cap_ok=false,priceplus=false,priceok=false,volummin=false;


        double percent,price_change;
        int db_id,coincounts=1,coininlist=0,unique=0;
        QDate cd = QDate::currentDate();
        QDateTime cdt = QDateTime::currentDateTime();
        QSqlRecord record;
        QFile csv_file;
        QString db_symbol,db_name, symbol,db_last_updated;
        // db_percent_change_1h had no initialiser and was only assigned when a
        // previous row was found, then written into the CSV report regardless.
        double db_volume_24h=0,db_percent_change_1h=0,db_market_cap=0,db_price=0;
        int json_year,json_mo,json_date,json_h, db_year,db_mo,db_date,db_h,db_min;
        //ui->messages->setText("Please wait.....");
        bool report=loadsettings("report").toBool();
        QString csv_string="Name,Volume new,Volume old,1h change,1h change old,Last updated, Old last updated";
        if (report) {
            QString csv_filename="report_"+exchange+"_"+cd.toString()+"_"+cdt.toString()+".csv";
            QString reportPath = loadsettings("reportpath").toString();
            csv_file.setFileName(reportPath+"/"+csv_filename);
            csv_file.open(QIODevice::WriteOnly | QIODevice::Text);
        }
        QTextStream outStream(&csv_file);
        if (report) outStream << csv_string+"\n";
        QStringList pairs=readpairs(),modeldatalist;
        QString stake=crypt;
        if (stake.contains("USD")) stake="USD";
        QString path = loadsettings("json_path").toString();
        if (path =="") path="./crypto_"+stake+".json";
        int top_1h=0, bottom_1h=0;
        QString top_symbol="",bottom_symbol="";
        bool autoupdatejson=loadsettings("autoupdatejson").toBool();
        dbtable=ui->tables->currentData().toString();
        // The table to compare against. createdb() below points dbtable at a
        // brand new empty table, so the previous one has to be remembered here
        // or every lookup in the loop finds nothing and the comparison columns
        // are all computed against zero.
        QString prevtable = dbtable;
        if ((timeupdatedb && autoupdatejson) || ui->actionUpdateJson->isChecked()) {
            create_db=true;
            cycles++;
            createdb();
        }
        coin_to = ui->cointo->value();
        coin_from = ui->coinfrom->value();

        // One query instead of one per coin. The old code ran
        // "SELECT * FROM t WHERE name=:name" inside the loop against a table
        // whose only index is its primary key - a full scan every time, so
        // 5000 coins meant 5000 scans of up to 5000 rows each.
        QHash<QString, PrevRow> prev;
        // The previous table's own timestamp, taken from its rows. The status
        // line used to report db_date/db_mo/db_h/db_min, which are parsed per
        // coin inside the loop and then read after it - so it showed whatever
        // the last coin happened to leave behind, and 0/0 0:00 whenever that
        // coin had no previous row.
        QString prevStamp;
        if (!prevtable.isEmpty()) {
            QSqlQuery prevqry(db);
            if (prevqry.exec("SELECT id,symbol,name,price,volume_24h,percent_change_1h,"
                             "market_cap,last_updated FROM \""+prevtable+"\"")) {
                while (prevqry.next()) {
                    PrevRow r;
                    r.id                = prevqry.value(0).toInt();
                    r.symbol            = prevqry.value(1).toString();
                    r.price             = prevqry.value(3).toDouble();
                    r.volume_24h        = prevqry.value(4).toDouble();
                    r.percent_change_1h = prevqry.value(5).toDouble();
                    r.market_cap        = prevqry.value(6).toDouble();
                    r.last_updated      = prevqry.value(7).toString();
                    if (prevStamp.isEmpty()) prevStamp = r.last_updated;
                    prev.insert(prevqry.value(2).toString(), r);
                }
            } else qDebug() << "Error reading previous table:" << prevqry.lastError().text();
        }

        btc_price = loadsettings(exchange.toLower()+"_stake_coin_price").toDouble();
        QJsonArray jsonArray = ReadJson(path+"/crypto_"+crypt+".json");

        // One transaction for the whole insert run. Without it SQLite commits
        // and fsyncs each row on its own, which is what made an update take
        // minutes: 5000 rows meant 5000 separate disk syncs.
        QSqlQuery insert_qry(db);
        if (create_db) {
            if (!db.transaction()) qDebug() << "No transaction:" << db.lastError().text();
            if (!insert_qry.prepare("INSERT INTO \""+dbtable+"\" (id,symbol,name,price,volume_24h,"
                                    "percent_change_1h,percent_change_24h,percent_change_7d,"
                                    "market_cap,last_updated) VALUES (?,?,?,?,?,?,?,?,?,?)"))
                qDebug() << "Insert prepare failed:" << insert_qry.lastError().text();
        }

        foreach (const QJsonValue & value, jsonArray) {

                QJsonObject data = value.toObject();

                int id = data["cmc_rank"].toInt();
                QString lastsymbol=symbol;
                symbol = data["symbol"].toString();
                QString name = data["name"].toString();
                QJsonObject quote = value["quote"].toObject();
                QJsonObject coin = quote[stake].toObject();
                double price = coin["price"].toDouble();
                double volume_24h = coin["volume_24h"].toDouble();
                double percent_change_1h = coin["percent_change_1h"].toDouble();
                double percent_change_24h = coin["percent_change_24h"].toDouble();
                double percent_change_7d = coin["percent_change_7d"].toDouble();
                double percent_change_30d = coin["percent_change_30d"].toDouble();
                double percent_change_60d = coin["percent_change_60d"].toDouble();
                double percent_change_90d = coin["percent_change_90d"].toDouble();
                QString last_updated = coin["last_updated"].toString();

                double market_cap = coin["market_cap"].toDouble();

                // Previous values for this coin, from the hash built once above.
                // Cleared each time round: leaving the last coin's values in
                // place is how a coin missing from the previous table used to
                // be compared against whichever coin came before it.
                db_id = 0; db_symbol.clear(); db_name.clear();
                db_price = 0; db_volume_24h = 0; db_percent_change_1h = 0;
                db_market_cap = 0; db_last_updated.clear();
                QHash<QString, PrevRow>::const_iterator pit = prev.constFind(name);
                if (pit != prev.constEnd()) {
                    db_id                = pit->id;
                    db_symbol            = pit->symbol;
                    db_name              = name;
                    db_price             = pit->price;
                    db_volume_24h        = pit->volume_24h;
                    db_percent_change_1h = pit->percent_change_1h;
                    db_market_cap        = pit->market_cap;
                    db_last_updated      = pit->last_updated;
                }
                QString last_updated_time = db_last_updated.mid(11,5)+"/"+last_updated.mid(11,5);
                json_year = last_updated.mid(0,4).toInt();
                json_mo = last_updated.mid(5,2).toInt();
                json_date = last_updated.mid(8,2).toInt();
                json_h = last_updated.mid(11,2).toInt();

                db_year = db_last_updated.mid(0,4).toInt();
                db_mo = db_last_updated.mid(5,2).toInt();
                db_date = db_last_updated.mid(8,2).toInt();
                db_h = db_last_updated.mid(11,2).toInt();
                db_min = db_last_updated.mid(14,2).toInt();


                QDate json_d(json_year,json_mo,json_date);
                QDate db_d(db_year,db_mo,db_date);
                QDateTime lastdbupdate(db_d,QTime(db_h,db_min));

                // db_price is 0 for a coin with no previous row - every coin,
                // on the run that creates the table. Dividing gave inf, which
                // then sorted and filtered as if it were a real number.
                price_change = (db_price > 0) ? (price/db_price*100)-100 : 0;
                if (db_last_updated == last_updated || symbol != db_symbol) price_change=0;
                if (top_1h<percent_change_1h) {
                    top_1h = percent_change_1h;
                    top_symbol = symbol;
                }
                if (bottom_1h>percent_change_1h) {
                    bottom_1h = percent_change_1h;
                    bottom_symbol = symbol;
                }
                if ((json_date > db_date || (json_date == db_date && json_h >= db_h+10)) && symbol == "ETH") ui->messages->setText("DB is over 10h old! From " +QString::number(db_date,'g',2)+"/"+QString::number(db_mo)+", time "+QString::number(db_h)+":"+QString::number(db_min));

                if (create_db) {
                    // Bound, not concatenated. The old string-built INSERT put
                    // the name between single quotes, so any coin named with an
                    // apostrophe produced a syntax error and was dropped.
                    insert_qry.addBindValue(id);
                    insert_qry.addBindValue(symbol);
                    insert_qry.addBindValue(name);
                    insert_qry.addBindValue(price);
                    insert_qry.addBindValue(volume_24h);
                    insert_qry.addBindValue(percent_change_1h);
                    insert_qry.addBindValue(percent_change_24h);
                    insert_qry.addBindValue(percent_change_7d);
                    insert_qry.addBindValue(market_cap);
                    insert_qry.addBindValue(last_updated);
                    if (!insert_qry.exec()) qDebug() << "Error " << insert_qry.lastError().text();
                }

                percent = (db_volume_24h > 0) ? (volume_24h/db_volume_24h)*100 : 0;
                if (crypt.contains("USD")) volume_24h = volume_24h/1000000;
                if ( db_market_cap < market_cap && marked_cap) marked_cap_ok = true;
                else if (!marked_cap) marked_cap_ok = true;

                if (percent >= volume_percent_min && percent < volume_percent_max && use_volume) volumeok=true;
                else if (!use_volume) volumeok=true;
                if (volum_min > volume_24h && volume_min_check) volummin=true;
                else if (!volume_min_check) volummin=true;
                if (price_change < price_change_to && price_change > price_change_from && change_price) priceplus=true;
                else if (!change_price) priceplus=true;
                if (percent_change_1h < to1h && percent_change_1h > from1h && change_1h) hourplus=true;
                else if (!change_1h) hourplus=true;
                if (percent_change_24h < to24h && percent_change_24h > from24h && change_24h) dayplus=true;
                else if (!change_24h) dayplus=true;
                if (percent_change_7d < to7d && percent_change_7d > from7d && change_7d) weekplus=true;
                else if (!change_7d) weekplus=true;
                if (price < pricemax && price > pricemin && pricefilter) priceok=true;
                else if (!pricefilter) priceok=true;
                // A coin with no row in the previous table has db_id 0, which
                // made the move read as minus its own rank - the column was
                // full of -121, -145, -691 on any newly built table.
                QString rankmove = (db_id == 0 || db_id-id == 0) ? "-"
                                                                 : QString::number(db_id-id);
                for ( const auto& i : pairs  )
                {
                    if (i == symbol) inrank = true;
                    if (i == lastsymbol) unique++;
                 }
                for ( const auto& i : pairs  ) //Write to tableview
                {
                    if ((priceok && weekplus && dayplus && hourplus && volumeok && volummin && i==symbol && inrank && marked_cap_ok && unique<2 && priceplus && coin_from <= coincounts && coincounts <= coin_to) || (!ui->filter->isChecked() && i==symbol && unique<2 && coin_from <= coincounts && coincounts <= coin_to)) {
                        modeldatalist << QString::number(id) << symbol << name << formatPrice(price) << QString::number(price_change, 'F', 2) << QString::number(volume_24h, 'F', 2) << QString::number(percent_change_1h, 'F', 2) << QString::number(percent_change_24h, 'F', 2) << QString::number(percent_change_7d, 'F', 2) << rankmove << last_updated_time;
                        if (report) {
                            csv_string=name+","+QString::number(volume_24h)+","+QString::number(db_volume_24h)+","+QString::number(percent_change_1h)+","+QString::number(db_percent_change_1h)+","+last_updated+","+db_last_updated+","+cd.toString()+","+cdt.toString();
                            outStream << csv_string+"\n";
                        }
                        coininlist++;
                    }
               }
                volumeok = false;
                volummin = false;
                weekplus = false;
                hourplus = false;
                dayplus = false;
                priceplus = false;
                priceok = false;
                unique = 0;
                marked_cap_ok = false;
                coincounts++;
                // A reload has nothing to write, so it stops once the
                // displayed range is filled. A run that is building a table
                // walks the whole list, so the table gets every coin the
                // exchange lists - 703 on Binance USDT, where the old cap of
                // 500 silently dropped the rest and they could never be
                // compared against next time.
                //
                // create_db, not actionUpdateJson: a timer update sets
                // create_db without ever checking that action, so it took the
                // first branch and wrote only coin_to coins - 200 here, worse
                // than the 500 the setting promised.
                if (!create_db && coin_to <= coincounts) break;


        }
        if (jsonArray.count() == 0) ui->messages->setText("Json file not found, please update json file");
        if (pairs.count() > 0 && jsonArray.count() > 0) {
            // Says which table the comparison columns are against and how many
            // coins it had, so an empty previous table is visible rather than
            // showing up as a screen full of zeroes.
            QString when;
            if (prevStamp.isEmpty()) when = "no earlier table to compare against";
            else {
                const QDateTime dt = stampOf(prevStamp);
                const QString stamp = dt.isValid() ? localStamp(dt) : prevStamp.left(16);
                // The table name is last and in brackets. It is the one thing
                // here nobody can read - USDT_18-10_10-18 is stake, day, month,
                // hour, minute - and it is already shown in the dropdown. It
                // stays because after an update the dropdown shows the new
                // table while the comparison was against the previous one, so
                // naming it is the only way to tell them apart.
                when = QString("compared against %1 coins from %2  (%3)")
                           .arg(prev.count()).arg(stamp).arg(prevtable);
            }
            ui->messages->setText(when);
        }
        // Close the transaction opened before the loop. Everything the run
        // inserted reaches disk here, in one commit.
        if (create_db && !db.commit()) {
            qDebug() << "Commit failed:" << db.lastError().text();
            db.rollback();
        }
        csv_file.close();
        create_db = false;
        if ((timeupdatedb && autoupdatejson) || ui->actionUpdateJson->isChecked()) {
            timeupdatedb=false;
            ui->actionUpdateJson->setChecked(false);
            if (autoupdatejson) autoupdatejson = false;
            fetchFromExchange();
        } else if (jsonArray.count() == 0 && !exchangeFetchTried) {
            // Nothing to show and no data file. Rather than sit empty telling
            // the user to go and find an API key, ask the exchange they have
            // already selected - no key needed, and it is the exchange whose
            // pairs they are about to trade.
            //
            // Once only. The reply calls reload_model, which lands back here,
            // and an exchange that returns nothing we can use would otherwise
            // have us asking it forever. Reset when the user picks a different
            // exchange or asks for an update.
            exchangeFetchTried = true;
            fetchFromExchange();
        }
        if (pairs.count() > 0 && jsonArray.count() > 0) ui->messages->setText(ui->messages->text()+", Found and added to list "+QString::number(coininlist) + " / Winner: " + top_symbol + "  " + QString::number(top_1h) + "% / Looser: " + bottom_symbol + "  " + QString::number(bottom_1h)+"%");
        return modeldatalist;
}



void MainWindow::combo_refresh(int comboindex)
{
    exchange = ui->comboBox->currentText();
    crypt = loadsettings(exchange.toLower() + "_stake").toString();
    exchangeFetchTried = false;   // a different exchange is worth asking again
    ui->tables->clear();
    QStringList found;
    for ( const auto& i : db.tables()  ) if (i.contains(crypt+"_")) found << i;
    std::sort(found.begin(), found.end(), [this](const QString &a, const QString &b){
        return tableMade(a) > tableMade(b);
    });
    for (const QString &i : found) ui->tables->addItem(tableLabel(i), i);
    ui->tables->setCurrentIndex(0);   // newest, as everywhere else
    dbtable=ui->tables->currentData().toString();
    if (dbtable=="") createdb();
    this->setWindowTitle("Cryptocurrency tool for Freqtrade, active stake coin "+crypt);
    model->setHeaderData(3, Qt::Horizontal, "Price "+crypt, Qt::DisplayRole);
    //qDebug() << "ComboRefresh";
    reload_model();
}


void MainWindow::on_filter_clicked()
{
        exchange = ui->comboBox->currentText();
        //qDebug() << "Filter reload model";
        reload_model();

}

void MainWindow::searchmodel(const QString& text)
{
    if(text.isEmpty())
        return;
    QModelIndexList indexes = ui->tableView->selectionModel()->selection().indexes();
    QModelIndexList matchList;
    int d_col=1;
    if (!indexes.isEmpty())
        matchList = ui->tableView->model()->match(ui->tableView->model()->index(0,ui->tableView->selectionModel()->selection().indexes().at(0).column()), Qt::EditRole, text, -1,  Qt::MatchFlags(Qt::MatchContains|Qt::MatchWrap));
    else
        matchList = ui->tableView->model()->match(ui->tableView->model()->index(0,d_col), Qt::EditRole, text, -1,  Qt::MatchFlags(Qt::MatchContains|Qt::MatchWrap));

    if(matchList.count()>=1){
        ui->tableView->setCurrentIndex(matchList.first());
        ui->tableView->scrollTo(matchList.first());
    }
}


void MainWindow::reload_model()
{
    // Set here rather than only in the constructor and combo_refresh. Changing
    // the stake coin in Settings updated the window title and left the column
    // reading "Price USDT" over prices quoted in BTC.
    if (model) model->setHeaderData(3, Qt::Horizontal, "Price "+crypt, Qt::DisplayRole);
    int row=0,i=0,col;
    QModelIndex index;
    QDateTime cdt=QDateTime::currentDateTime();
    if (timeroff <= cdt) {
        timeupdatedb=true;
        timeroff=QDateTime::currentDateTime().addMSecs(timer->remainingTime());
    }
    QStringList modellist = initializemodel();
    model->setSortRole(Qt::UserRole);
    model->setRowCount(modellist.length()/colums);
    while (i < modellist.length()-1) {
       for (col=0;col<colums;col++) {
         index=model->index(row,col,QModelIndex());
         const QString cell = modellist[i];
         // Price and rank move keep the text they were given; the rest are
         // numbers. The old conditions overlapped - columns 1-3 were written
         // as strings and then columns 3-8 again as doubles - so the price
         // column ended up a raw double and Qt printed small ones in
         // scientific notation, which is where 1.7e-07 came from. Rank move
         // went through toInt(), turning the "-" for a coin with no previous
         // row into 0, which is why that column was a row of zeroes.
         switch (col) {
           case 0:  model->setData(index, cell.toInt());    break;   // rank
           case 1:
           case 2:  model->setData(index, cell);            break;   // symbol, name
           case 3:  model->setData(index, cell);            break;   // price, already formatted
           case 9:  model->setData(index, cell);            break;   // rank move, may be "-"
           case 10: model->setData(index, cell);            break;   // time
           default: model->setData(index, cell.toDouble()); break;   // the percentages
         }
         // Sorting reads this, so a column displayed as text still sorts by
         // its number: price by value rather than alphabetically, and "-"
         // as nothing moved.
         model->setData(index, cell.toDouble(), Qt::UserRole);
         model->setData(index, Qt::AlignCenter, Qt::TextAlignmentRole);
         i++;
        }
      row++;
    }
    // Re-apply whatever the header is showing. Filling the model with setData
    // does not re-sort it, so the view kept the order the data arrived in -
    // volume, highest first, because that is how the exchange reply is
    // written - while the header still showed the Rank arrow from the one
    // sortByColumn call in the constructor. The arrow and the rows agree now,
    // and a column the user clicked stays sorted across a reload.
    if (ui->tableView->isSortingEnabled())
        model->sort(ui->tableView->horizontalHeader()->sortIndicatorSection(),
                    ui->tableView->horizontalHeader()->sortIndicatorOrder());
}


void MainWindow::calc_profit()
{
    //Adds daily profit to totalsum and calculate a new day.
    int i;
    float dailyprofit=5,percent,start=250,days=30;
    for (i=1;i<=days;i++) {
        percent = (dailyprofit/start)*100;
        start += dailyprofit;
        qDebug() << "Percent " << percent << "\n";
        dailyprofit = (start * (1 + (percent/100))) - start;
        //dailyprofit = (dailyprofit/percent)+dailyprofit;
        qDebug() << "Day: " << i << " - Daily: " << dailyprofit << " Total: " << start << "\n";
        //start = start+dailyprofit;
    }
    //((490−350) ÷350)×100
}

void MainWindow::on_actionUpdateJson_changed()
{
    ui->messages->setText("Updating prices, please wait...");
    ui->messages->show();
    exchangeFetchTried = false;   // an explicit Update always asks again
    reload_model();
}

void MainWindow::on_tables_activated(int index)
{
    dbtable=ui->tables->currentData().toString();
    initializeModel(sqlmodel);
    reload_model();
}

// Ask the selected exchange for every symbol it trades, in one request and
// with no API key. CoinMarketCap needed a key, charged for it, rate limited
// it, and reported a price averaged across exchanges rather than the price
// this exchange would actually fill at.
void MainWindow::fetchFromExchange()
{
    const QString ex = exchange.toLower();
    QUrl url;
    if (ex == "binance")      url = QUrl("https://api.binance.com/api/v3/ticker/24hr");
    else if (ex == "kucoin")  url = QUrl("https://api.kucoin.com/api/v1/market/allTickers");
    else if (ex == "gateio")  url = QUrl("https://api.gateio.ws/api/v4/spot/tickers");
    else if (ex == "kraken") {
        // Kraken's ticker is keyed by its own pair codes - XXBTZUSD, ADAUSDT -
        // so the pair list has to come first to learn which code is which coin.
        pendingPairs.clear();
        url = QUrl("https://api.kraken.com/0/public/AssetPairs");
    }
    else {
        ui->messages->setText("No exchange source for "+exchange+" yet.");
        return;
    }
    startBusy("Fetching prices from "+exchange);
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    manager->get(request);
}

// Turn an exchange ticker into the shape the rest of the program already
// reads, so ReadJson and the whole display path stay as they are. Market cap
// and rank are not something an exchange knows, so they come from CoinGecko,
// which also needs no key; without it the coins are ranked by turnover.
// CoinGecko, one page of 250 at a time. Four pages covers the top 1000 by
// market cap, which is more than any of these exchanges lists against a
// single stake coin.
void MainWindow::fetchGeckoPage(int page)
{
    QString vs = crypt; if (vs.contains("USD")) vs = "usd";
    QNetworkRequest gq(QUrl("https://api.coingecko.com/api/v3/coins/markets?vs_currency="
                            +vs.toLower()+"&order=market_cap_desc&per_page=250&page="
                            +QString::number(page)+"&price_change_percentage=1h,24h,7d"));
    gq.setRawHeader("Accept", "application/json");
    manager->get(gq);
}

QByteArray MainWindow::exchangeToCmcJson(const QByteArray &tickers, const QJsonArray &gecko)
{
    QString stake = crypt;
    if (stake.contains("USD")) stake = "USD";
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

    // symbol -> (rank, market cap, 1h, 7d). CoinGecko lists several coins under
    // one symbol, so the first wins: the response is ordered by market cap.
    struct Extra { int rank=0; double cap=0, h1=0, d7=0; bool have=false; };
    QHash<QString, Extra> extra;
    for (const QJsonValue &v : gecko) {
        QJsonObject o = v.toObject();
        QString sym = o["symbol"].toString().toUpper();
        if (sym.isEmpty() || extra.contains(sym)) continue;
        Extra e;
        e.rank = o["market_cap_rank"].toInt();
        e.cap  = o["market_cap"].toDouble();
        e.h1   = o["price_change_percentage_1h_in_currency"].toDouble();
        e.d7   = o["price_change_percentage_7d_in_currency"].toDouble();
        e.have = true;
        extra.insert(sym, e);
    }

    struct Row { QString sym; double price, vol, ch24; };
    QList<Row> rows;
    QJsonDocument doc = QJsonDocument::fromJson(tickers);

    const QString ex = exchange.toLower();
    if (ex == "binance") {
        for (const QJsonValue &v : doc.array()) {
            QJsonObject o = v.toObject();
            QString s = o["symbol"].toString();
            // The ticker concatenates base and quote with no separator, so the
            // stake coin is the suffix to strip.
            if (!s.endsWith(crypt) || s.size() <= crypt.size()) continue;
            Row r;
            r.sym   = s.left(s.size()-crypt.size());
            r.price = o["lastPrice"].toString().toDouble();
            r.vol   = o["quoteVolume"].toString().toDouble();
            r.ch24  = o["priceChangePercent"].toString().toDouble();
            if (r.vol > 0) rows.append(r);
        }
    } else if (ex == "kucoin") {               // BASE-QUOTE, rate as a fraction
        for (const QJsonValue &v : doc.object()["data"].toObject()["ticker"].toArray()) {
            QJsonObject o = v.toObject();
            QStringList parts = o["symbol"].toString().split('-');
            if (parts.size() != 2 || parts[1] != crypt) continue;
            Row r;
            r.sym   = parts[0];
            r.price = o["last"].toString().toDouble();
            r.vol   = o["volValue"].toString().toDouble();
            r.ch24  = o["changeRate"].toString().toDouble()*100;
            if (r.vol > 0) rows.append(r);
        }
    } else if (ex == "gateio") {               // BASE_QUOTE, percent already
        for (const QJsonValue &v : doc.array()) {
            QJsonObject o = v.toObject();
            QStringList parts = o["currency_pair"].toString().split('_');
            if (parts.size() != 2 || parts[1] != crypt) continue;
            Row r;
            r.sym   = parts[0];
            r.price = o["last"].toString().toDouble();
            r.vol   = o["quote_volume"].toString().toDouble();
            r.ch24  = o["change_percentage"].toString().toDouble();
            if (r.vol > 0) rows.append(r);
        }
    } else if (ex == "kraken") {
        // Two replies: the pair list says which code is which coin, the ticker
        // carries the numbers. Kraken reports no 24h change and no turnover,
        // so both are worked out - change from today's opening price, turnover
        // as the 24h volume weighted average times the 24h volume.
        QHash<QString,QString> base;           // kraken code -> coin symbol
        const QJsonObject pairs = QJsonDocument::fromJson(pendingPairs)
                                      .object()["result"].toObject();
        for (auto it = pairs.begin(); it != pairs.end(); ++it) {
            const QJsonObject p = it.value().toObject();
            const QStringList ws = p["wsname"].toString().split('/');
            if (ws.size() == 2 && ws[1] == crypt) base.insert(it.key(), ws[0]);
        }
        const QJsonObject tick = doc.object()["result"].toObject();
        for (auto it = tick.begin(); it != tick.end(); ++it) {
            if (!base.contains(it.key())) continue;
            const QJsonObject o = it.value().toObject();
            const double last = o["c"].toArray().at(0).toString().toDouble();
            const double open = o["o"].toString().toDouble();
            const double vol  = o["v"].toArray().at(1).toString().toDouble();
            const double vwap = o["p"].toArray().at(1).toString().toDouble();
            Row r;
            r.sym   = base.value(it.key());
            // Kraken writes bitcoin as XBT and dogecoin as XDG. CoinGecko and
            // every other exchange here use BTC and DOGE, so without this the
            // two biggest coins on the list would carry no market cap or rank.
            if (r.sym == "XBT") r.sym = "BTC";
            else if (r.sym == "XDG") r.sym = "DOGE";
            r.price = last;
            r.vol   = vwap * vol;
            r.ch24  = (open > 0) ? (last-open)/open*100 : 0;
            if (r.vol > 0) rows.append(r);
        }
    }

    // Rank by turnover, then let CoinGecko's own rank win where it has one.
    std::sort(rows.begin(), rows.end(),
              [](const Row &a, const Row &b){ return a.vol > b.vol; });

    // Rank has to mean one thing. CoinGecko gives a real market cap rank for
    // the coins it covers; the rest had been numbered by their position in
    // this volume-sorted list, which put a long-tail coin at "5" beside a
    // genuine number 5. Anything unranked is numbered after the ranked ones
    // instead, keeping the column a single ordering.
    int maxrank = 1000;
    for (const Row &r : rows) {
        const Extra e = extra.value(r.sym);
        if (e.have && e.rank > maxrank) maxrank = e.rank;
    }
    int unranked = maxrank;

    QJsonArray data;
    for (int i = 0; i < rows.size(); i++) {
        const Row &r = rows[i];
        const Extra e = extra.value(r.sym);
        QJsonObject q;
        q["price"]              = r.price;
        q["volume_24h"]         = r.vol;
        q["percent_change_1h"]  = e.have ? e.h1 : 0.0;
        q["percent_change_24h"] = r.ch24;
        q["percent_change_7d"]  = e.have ? e.d7 : 0.0;
        q["market_cap"]         = e.cap;
        q["last_updated"]       = now;
        QJsonObject quote; quote[stake] = q;
        QJsonObject coin;
        coin["cmc_rank"] = (e.have && e.rank > 0) ? e.rank : ++unranked;
        coin["symbol"]   = r.sym;
        coin["name"]     = r.sym;        // an exchange ticker carries no long name
        coin["quote"]    = quote;
        data.append(coin);
    }
    QJsonObject root; root["data"] = data;
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

void MainWindow::replyFinished (QNetworkReply *reply)
{
    if(reply->error())
    {
        // CoinGecko only supplies market cap, rank and the 1h/7d figures. If it
        // is down or rate limiting us, the exchange prices are still good and
        // are worth writing without it.
        if (reply->url().host().contains("coingecko") && !pendingTickers.isEmpty()) {
            // Whatever pages did arrive are still worth using.
            QByteArray body = exchangeToCmcJson(pendingTickers, geckoRows);
            pendingTickers.clear();
            geckoRows = QJsonArray();
            QString path = loadsettings("json_path").toString();
            if (path == "") path = ".";
            QFile file(path+"/crypto_"+crypt+".json");
            if (file.open(QFile::WriteOnly)) { file.write(body); file.close(); }
            stopBusy();
            ui->messages->setText("Prices from "+exchange+"; no market cap (CoinGecko: "
                                  +reply->errorString()+")");
            reload_model();
        } else { stopBusy(); ui->messages->setText("ERROR! "+reply->errorString()); }
    }
    else
    {
        //ui->transferLog->appendPlainText(reply->header(QNetworkRequest::ContentTypeHeader).toString());
        //ui->transferLog->appendPlainText(reply->header(QNetworkRequest::LastModifiedHeader).toDateTime().toString());
        //ui->transferLog->appendPlainText(reply->header(QNetworkRequest::ContentLengthHeader).toString());
        //ui->transferLog->appendPlainText(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toString());
        //ui->transferLog->appendPlainText(reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString());
        //ui->transferLog->appendPlainText("OK");
        const QString host = reply->url().host();
        QByteArray body = reply->readAll();

        // An exchange ticker is only half the answer: ask CoinGecko for the
        // market caps and ranks, then convert both together.
        if (host.contains("kraken") && reply->url().path().contains("AssetPairs")) {
            pendingPairs = body;            // now ask for the numbers
            QNetworkRequest t(QUrl("https://api.kraken.com/0/public/Ticker"));
            t.setRawHeader("Accept", "application/json");
            manager->get(t);
            reply->deleteLater();
            return;
        }
        if (host.contains("binance") || host.contains("kucoin")
            || host.contains("gateio") || host.contains("kraken")) {
            pendingTickers = body;
            geckoRows = QJsonArray();
            geckoPage = 1;
            fetchGeckoPage(geckoPage);
            reply->deleteLater();
            return;
        }
        if (host.contains("coingecko")) {
            const QJsonArray page = QJsonDocument::fromJson(body).array();
            for (const QJsonValue &v : page) geckoRows.append(v);
            // Keep asking while the pages are full and we are inside the top
            // 1000. A short page means the list has run out.
            if (page.count() == 250 && geckoPage < 4) {
                busyText = "Fetching market caps ("+QString::number(geckoRows.count())+")";
                fetchGeckoPage(++geckoPage);
                reply->deleteLater();
                return;
            }
            body = exchangeToCmcJson(pendingTickers, geckoRows);
            pendingTickers.clear();
            geckoRows = QJsonArray();
        }

        QString path = loadsettings("json_path").toString();
        if (path == "") path = ".";
        QFile *file = new QFile(path+"/crypto_"+crypt+".json");
        if(file->open(QFile::WriteOnly))
        {
            file->write(body);
            file->flush();
            file->close();
        }
        delete file;
        reload_model();
    }

    reply->deleteLater();
}



// The path the pair list is written to, and the one the simulator reads.
QString MainWindow::pairFilePath()
{
    QString dir = loadsettings("cryptolistwrite").toString();
    if (dir == "") dir = ".";
    return dir+"/"+crypt.toLower()+"_"+exchange.toLower()+".txt";
}

// Lifted out of on_fileButton_clicked so that the startup path can write the
// same file without a button press.
bool MainWindow::writePairFile(const QString &filename)
{
    QFile fileout(filename);
    int row=0,col=1,rows=model->rowCount();
    QStringList pairs;
    bool doub=false;
    QModelIndex index=model->index(row,col,QModelIndex());

    if (!fileout.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qDebug() << "Error opening file!" << fileout.errorString();
        return false;
    }
    QTextStream out(&fileout);
    while (model->data(index.sibling(index.row(),col)).toString() != "")
    {
        for ( const auto& i : pairs  ) if (i==model->data(index.sibling(index.row(),col)).toString()) doub = true;
        pairs << model->data(index.sibling(index.row(),col)).toString();

        if (row==rows-1 && !doub)
            out << "\t\t\t\"" << model->data(index.sibling(index.row(),col)).toString() << "/" << crypt <<"\"\n";
        else if (!doub)
            out << "\t\t\t\"" << model->data(index.sibling(index.row(),col)).toString() << "/" << crypt <<"\",\n";
        row++;
        doub=false;
        index=model->index(row,0,QModelIndex());
    }
    fileout.close();
    return !pairs.isEmpty();
}

void MainWindow::on_fileButton_clicked()
{
    const QString f = pairFilePath();
    if (writePairFile(f)) ui->messages->setText("Pairs written to file -> "+f);
    else ui->messages->setText("Nothing to write - no coins in the table.");
}


void MainWindow::on_filterButton_clicked()
{
    coinfilterDialog coinfilter;
    QObject::connect(&coinfilter, SIGNAL(destroyed()), this, SLOT(reload_model()));
    coinfilter.setModal(true); // if nomodal is needed then create pointer inputdialog *datesearch; in mainwindow.h private section, then here use inputdialog = new datesearch(this); datesearch.show();
    coinfilter.exec();
}


void MainWindow::on_settingsButton_clicked()
{
    settingsDialog settingsdialog;
    QObject::connect(&settingsdialog, SIGNAL(destroyed()), this, SLOT(reload_model()));
    settingsdialog.setModal(true); // if nomodal is needed then create pointer inputdialog *datesearch; in mainwindow.h private section, then here use inputdialog = new datesearch(this); datesearch.show();
    settingsdialog.exec();
    ui->filter->setChecked(false);
    tableage();
    this->setWindowTitle("Cryptocurrency tool for Freqtrade, active stake coin "+crypt);
}


void MainWindow::on_stocksButton_clicked()
{
    stocksDialog stocksdialog;
    stocksdialog.setModal(true); // if nomodal is needed then create pointer inputdialog *datesearch; in mainwindow.h private section, then here use inputdialog = new datesearch(this); datesearch.show();
    stocksdialog.exec();
}

void MainWindow::on_coffee_clicked()
{
    QMessageBox msgBox;
    QClipboard *clipboard=QGuiApplication::clipboard();
    msgBox.setWindowTitle("Coffee");
    msgBox.setText("A coffee for creator \nBTC bc1qt4jv89m5gy62e64j9kwyhu7n65s0yhp4nqayag\nETH 0x9129B88AA1fEE2545d1123e71e9Fa2c43C075979\nSOL 3s4nqsu2WiPFrXSmxKY7U3zX4RtKCEgczaNkVBwcgdXS\nZEC t1fb8QAsRdNT2sF6LXoYsHSmHLv18UpPW9D\nAppreciated");
    QAbstractButton* pButtonYes = msgBox.addButton("Copy to clipboard", QMessageBox::YesRole);
    msgBox.exec();
    if (msgBox.clickedButton()==pButtonYes) {
        clipboard->setText("BTC bc1qt4jv89m5gy62e64j9kwyhu7n65s0yhp4nqayag\nETH 0x9129B88AA1fEE2545d1123e71e9Fa2c43C075979\nSOL 3s4nqsu2WiPFrXSmxKY7U3zX4RtKCEgczaNkVBwcgdXS\nZEC t1fb8QAsRdNT2sF6LXoYsHSmHLv18UpPW9D");
    }
}
