/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License or (at your option) version 3 or any later version
 * accepted by the membership of KDE e.V. (or its successor approved
 * by the membership of KDE e.V.), which shall act as a proxy
 * defined in Section 14 of version 3 of the license.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef darklyeffectloader_h
#define darklyeffectloader_h

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVersionNumber>

namespace Darkly
{

// The content below a floating title bar is rounded by a KWin effect, roundedcontent, which is
// installed along with the decoration. By itself KWin would not always come to use it:
//
//  - KWin looks for effects when it starts, and never again. The decoration is loaded as soon
//    as it is chosen, so the effect was missing until the next login if Darkly had just been
//    installed. But KWin loads an effect at any time if it is asked to.
//  - A library that was loaded stays in memory, and is what KWin gets for the same file name
//    from then on. After an update that would be the effect as it was before.
//  - KWin loads an effect only if it was built with the very version that is running: one
//    built with 6.8.4 is turned down by master, which is 6.8.80, and the other way round.
//    That effect works with both, see RunningKWin there, and a decoration is loaded whatever
//    it was built with.
//
// So KWin is asked from here to load the effect: when it loads the decoration, and when an
// update has put another one in its place. That way no package has to see to it. In the last
// two cases the effect is offered as a static plugin before that, the kind that KWin has built
// in, prefers to a file, and does not check the version of. All else stays with KWin: whether
// the effect is enabled in the settings, and asking it whether it can work there.
//
// There is no such way for the decoration, which is the one from before until the next login.
class EffectLoader : public QObject
{
    Q_OBJECT

public:
    //* called when the decoration is loaded, which KWin does before it loads its effects
    static void start();

private:
    EffectLoader();

    void look();
    bool offer(const QString &file) const;
    bool willDo(const QVersionNumber &built) const;
    void load(QObject *effects, bool instead, const QString &before);

    //* the version of KWin
    const QVersionNumber m_running;

    //* tells of a change in the folders that effects are installed in
    QFileSystemWatcher m_watcher;
    //* until the change is complete
    QTimer m_settled;

    //*@name the effect's file as it was the last time
    //@{
    QString m_path;
    QDateTime m_changed;
    //@}

    //* how often another one has taken its place
    int m_updates = -1;
    //* the file name that KWin has it by
    QString m_used;
};

}

#endif
