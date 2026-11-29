#include "editor/ui/support/TestApplication.h"

#include <QApplication>
#include <QProcessEnvironment>
#include <QString>
#include <QtCore/qstringliteral.h>

namespace Client::Tests
{
QApplication& TestApplication()
{
    static char executable[] = "editor-ui-test";
    static char platformOption[] = "-platform";
    static char offscreen[] = "offscreen";
    static char* defaultArguments[] = {executable, platformOption, offscreen, nullptr};
    static char* customArguments[] = {executable, nullptr};
    static const bool defaultPlatform =
        !QProcessEnvironment::systemEnvironment().contains(QStringLiteral("QT_QPA_PLATFORM"));
    static int argc = defaultPlatform ? 3 : 1;
    static QApplication application(argc, defaultPlatform ? defaultArguments : customArguments);
    return application;
}
} // namespace Client::Tests
