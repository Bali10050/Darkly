/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#ifndef OVERRIDES_H
#define OVERRIDES_H

/**
 * Some controls of applications and libraries paint their background on their own, so that a style is not able to change it. They are
 * replaced by the files in the "overrides" folder when they are loaded. Nothing has to be changed in the applications for this.
 *
 * To add a control:
 * - Put a file into the folder, with the path that the original has in the resources of the application, without the "/qt/qml" at its start.
 *   The pages of System Settings are an exception, they have a path that starts with "/kcm"
 * - Add it to the list in CMakeLists.txt
 * - Use the original as its base: it is available as Originals.NameOfTheFile. This way, only the appearance changes, while everything else is
 *   the same as in the installed version
 * - Write "// requires: " into the first lines of the file, followed by a part of the original. The replacement is not used if the
 *   original does not contain it, for example because it has changed in a newer version of the application
 */
namespace Darkly::Overrides
{

//* has to be called before the controls are loaded
void install();

}

#endif
