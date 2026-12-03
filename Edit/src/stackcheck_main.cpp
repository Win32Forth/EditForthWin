#include "ForthGlossary.h"
#include "ForthSourceHighlight.h"
#include "ForthStackCatalog.h"
#include "ForthStackEffect.h"

#include <QCoreApplication>
#include <QTextStream>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);
    QStringList fails = ForthStackEffect::selfCheckFailures();
    fails << ForthStackCatalog::checkFailures();
    fails << ForthSourceHighlight::selfCheckFailures();
    if (fails.isEmpty()) {
        out << "stack-check-ok\n";
        return 0;
    }
    for (const QString &fail : fails)
        err << fail << "\n";
    err << fails.size() << " failed\n";
    return 1;
}
