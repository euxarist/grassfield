import QtQuick
import "Backups.js" as Backups

// The words of General > Backups (docs/specs/backup.md): what grassfield-backup's reasons and states mean, for the pane and its sheets.
QtObject {
    // "today, 14:05", "yesterday, 14:05", or the date and the time: inside a sentence.
    function when(ms: double): string {
        if (ms <= 0)
            return "";
        const d = new Date(ms);
        const time = d.toLocaleTimeString(Qt.locale(), Locale.ShortFormat);
        const day = new Date();
        if (d.toDateString() === day.toDateString())
            return qsTr("today, %1").arg(time);
        day.setDate(day.getDate() - 1);
        if (d.toDateString() === day.toDateString())
            return qsTr("yesterday, %1").arg(time);
        return qsTr("%1, %2", "a date, a time").arg(d.toLocaleDateString(Qt.locale(), Locale.ShortFormat)).arg(time);
    }

    // The same alone, in a list.
    function whenAlone(ms: double): string {
        const s = when(ms);
        return s.charAt(0).toLocaleUpperCase() + s.substring(1);
    }

    function size(bytes: double): string {
        return Qt.locale().formattedDataSize(bytes, 1, Locale.DataSizeSIFormat);
    }

    function kind(id: string): string {
        switch (id) {
        case "disk":
            return qsTr("Disk");
        case "s3":
            return qsTr("Online storage");
        case "sftp":
            return qsTr("Server");
        case "smb":
            return qsTr("Shared folder");
        case "webdav":
            return qsTr("Online files");
        case "rclone":
            return qsTr("Cloud");
        }
        return qsTr("Folder on this computer");
    }

    function symbol(id: string): string {
        return ({disk: "drive-external", s3: "cloud", sftp: "network-wired", smb: "network-wired", webdav: "cloud", rclone: "cloud"})[id] ?? "folder";
    }

    // A place, in one line.
    function status(place: var): string {
        return stateText(Backups.placeState(place), place);
    }

    function stateText(state: string, place: var): string {
        switch (state) {
        case "damaged":
            return qsTr("Damaged data found");
        case "nosheet":
            return qsTr("Waiting for the recovery sheet");
        case "new":
            return qsTr("No backup yet");
        case "ok":
            return place.unread > 0 ? qsTr("Last backup: %1 (files not read: %2)").arg(when(place.lastSuccess)).arg(Number(place.unread).toLocaleString(Qt.locale(), "f", 0))
                : qsTr("Last backup: %1").arg(when(place.lastSuccess));
        case "absent":
            return qsTr("Not connected");
        case "missing":
            return qsTr("The backups are no longer there");
        case "stopped":
            return qsTr("The last backup was stopped");
        case "offline":
            return qsTr("Cannot be reached");
        case "full":
            return qsTr("Full");
        case "homefull":
            return qsTr("This computer’s disk is full");
        case "metered":
            return qsTr("Waiting for a connection that isn’t metered");
        }
        return qsTr("The last backup did not work");
    }

    // Where a snapshot of the system comes from (Snapshots.origin).
    function origin(o: var): string {
        switch (o.kind) {
        case "settings":
            return qsTr("Made in Settings");
        case "update":
            return qsTr("Omarchy %1").arg(o.detail);
        }
        return o.detail;
    }

    // Why a snapshot verb did not work (ADR-0105); a closed password dialog says nothing.
    function snapshotReason(code: string): string {
        switch (code) {
        case "denied":
            return qsTr("Only an administrator can use the system’s snapshots.");
        case "config":
            return qsTr("Omarchy makes no snapshots on this computer.");
        case "software":
            return qsTr("Software is being installed or removed. Try again when it is over. If nothing is running, an installation was cut short: type grassland doctor in a terminal.");
        case "entry":
            return qsTr("This computer cannot start from this snapshot any more.");
        case "starter":
            return qsTr("This computer cannot start from a snapshot chosen here.");
        case "restore":
            return qsTr("Omarchy will restore the system at the next start. Restart first.");
        }
        return qsTr("The system’s snapshots cannot be used now. Try again in a moment.");
    }

    // Why something did not work: a sentence, and what to do when there is something to do.
    function reason(code: string): string {
        switch (code) {
        case "absent":
            return qsTr("The disk isn’t connected. Connect it and try again.");
        case "missing":
            return qsTr("The backups are no longer where they were. Remove this place, or put its folder back.");
        case "other":
            return qsTr("There are other backups in this place now. Remove it, then add it again.");
        case "none":
            return qsTr("There are no backups in this place.");
        case "needsKey":
            return qsTr("This place already has backups. Enter their recovery key, or choose their recovery sheet.");
        case "key":
            return qsTr("The recovery key doesn’t open these backups.");
        case "sheet":
            return qsTr("This file isn’t a recovery sheet.");
        case "nosheet":
            return qsTr("Backups start once the recovery sheet is saved.");
        case "othersheet":
            return qsTr("This file is the recovery sheet of other backups: without it, nobody could open them again. Choose another name.");
        case "vault":
            return qsTr("The Vault didn’t give the key of the backups. Unlock it and try again. If the Vault is new, give it the key back: “Use Existing Backups…”, then the same place and its recovery sheet.");
        case "offline":
            return qsTr("The server doesn’t answer. Check the address and your connection.");
        case "login":
            return qsTr("The server refused the connection. Check the name and the keys.");
        case "hostkey":
            return qsTr("This computer doesn’t know this server yet, or the server has changed. Connect to it once from a terminal, then try again.");
        case "metered":
            return qsTr("The connection is metered: online backups wait for another one.");
        case "battery":
            return qsTr("The battery is low: the backup waits for the power adapter.");
        case "full":
            return qsTr("There is no space left in this place. Leave folders out, or add another place.");
        case "homefull":
            return qsTr("There isn’t enough space left on this computer’s disk. Free some, then try again.");
        case "readonly":
            return qsTr("This place cannot be written to.");
        case "busy":
            return qsTr("Another computer or program is using these backups. Try again in a moment.");
        case "occupied":
            return qsTr("The folder “Grassfield Backups” is already there, with something else in it.");
        case "already":
            return qsTr("This place is already in the list.");
        case "outside":
            return qsTr("Choose a folder inside your home folder.");
        case "stopped":
            return qsTr("It was stopped.");
        case "timeout":
            return qsTr("It took too long and was stopped. The next backup goes on from what is saved.");
        case "program":
            return qsTr("A program that backups need isn’t installed.");
        case "state":
            return qsTr("The settings of the backups cannot be read.");
        case "address":
            return qsTr("This address isn’t valid.");
        case "bucket":
            return qsTr("This storage name isn’t valid.");
        case "user":
            return qsTr("This user name isn’t valid.");
        case "port":
            return qsTr("This port isn’t valid.");
        case "folder":
            return qsTr("This folder isn’t valid.");
        case "plain":
            return qsTr("This address isn’t encrypted: someone on the way could see and change what is sent. Use https:// if you can.");
        case "onplace":
            return qsTr("The backups are there: the sheet would be lost with them. Choose another disk or folder.");
        case "interrupted":
            return qsTr("The computer or the program stopped before the end.");
        case "share":
            return qsTr("The server shares no folder of this name. The address is like smb://server/folder.");
        case "certificate":
            return qsTr("The certificate of this server can’t be trusted: nothing was sent to it.");
        case "rclone":
            return qsTr("This place needs rclone, a free program that isn’t installed.");
        case "locked":
            return qsTr("The settings of rclone are locked with a password: backups can’t use them.");
        case "cloud":
            return qsTr("This cloud isn’t in the settings of rclone any more.");
        }
        return qsTr("Something went wrong. Try again in a moment.");
    }

    // Why a place gets no backup, with what helps there: a full one is not emptied of what nobody may remove, and "One year" is the least.
    function placeReason(code: string, place: var, keep: string): string {
        if (code !== "full")
            return reason(code);
        const others = Number(place.others).toLocaleString(Qt.locale(), "f", 0);
        return place.others > 0 ? reason(code) + " " + qsTr("Backups there that this computer did not make, or made before it was installed again: %1. They are never removed from here.").arg(others)
            : keep === "all" ? qsTr("There is no space left in this place. Leave folders out, keep the backups for less time, or add another place.") : reason(code);
    }

    // The last restore, in one line and the next ones: how it ended, and where the files it replaced are.
    function restored(last: var): string {
        const name = last.folder.substring(last.folder.lastIndexOf("/") + 1);
        const where = name === "" ? "" : last.mode === "new" ? qsTr("The files are in “%1”, in your home folder.").arg(name)
            : qsTr("The versions that were replaced are in “%1”, in your home folder.").arg(name);
        const how = last.reason === "" ? qsTr("Last restore: %1").arg(when(last.time)) : qsTr("The last restore did not finish. %1").arg(reason(last.reason));
        return where === "" ? how : how + "\n" + where;
    }

    // What a run does now.
    function phase(progress: var): string {
        switch (progress === null ? "" : progress.phase) {
        case "copy":
            return progress.name !== "" ? qsTr("Copying to “%1”").arg(progress.name) : qsTr("Copying");
        case "tidy":
            return qsTr("Removing old backups");
        case "check":
            return qsTr("Checking the backups");
        case "prepare":
        case "":
            return qsTr("Preparing");
        }
        if (progress.fraction < 0)
            return qsTr("In progress");
        const percent = qsTr("%1%", "progress").arg(Math.floor(progress.fraction * 100));
        return progress.total > 0 ? qsTr("%1: %2 of %3", "a percentage, two sizes").arg(percent).arg(size(progress.done)).arg(size(progress.total)) : percent;
    }
}
