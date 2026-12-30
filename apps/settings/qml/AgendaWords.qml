import QtQuick

// The words of Agenda (docs/specs/agenda.md): what grassfield-agenda's states and reasons mean, for the pane and its sheets.
QtObject {
    readonly property BackupWords times: BackupWords {}

    // Whose account it is, in one line.
    function owner(account: var): string {
        if (account.kind === "file")
            return qsTr("File on this computer");
        return account.user !== "" && account.host !== "" ? qsTr("%1 on %2", "a user name, a server").arg(account.user).arg(account.host) : account.host;
    }

    function status(account: var): string {
        const read = account.read > 0 ? qsTr("Last read: %1").arg(times.when(account.read)) : qsTr("Never read");
        switch (account.state) {
        case "refused":
            return account.kind === "address" ? qsTr("This address does not open the calendar any more. %1").arg(read) : qsTr("The password is refused. %1").arg(read);
        case "unreachable":
            return account.kind === "file" ? qsTr("The file cannot be read. %1").arg(read) : qsTr("Cannot be reached. %1").arg(read);
        case "unreadable":
            return qsTr("Too large or too damaged to be read. %1").arg(read);
        case "locked":
            return qsTr("The Vault is locked: refresh to unlock it. %1").arg(read);
        }
        return read;
    }

    // What to type or to choose for a provider (Agenda.js PROVIDERS), and where to find it. The names of other people's services are not
    // translated: they are given as they are (R-4.8.6).
    function help(provider: string): string {
        switch (provider) {
        case "google":
            return qsTr("On %1, open the settings of one of your calendars and copy its “Secret address in iCal format”. Do the same for each calendar.").arg("calendar.google.com");
        case "icloud":
            return qsTr("The e-mail address of your account, and an app password made for Grassfield on %1. Your usual password does not work here.").arg("account.apple.com");
        case "nextcloud":
            return qsTr("The address you open in your browser, and an app password: in Nextcloud, open the settings, then Security.");
        case "outlook":
            return qsTr("In Outlook on the web, open the settings, then Calendar, then Shared calendars. Publish your calendar and copy its ICS link. A work account may not allow it.");
        case "server":
            return qsTr("Any server that speaks CalDAV, such as Fastmail. If your account asks for a code too, make an app password there.");
        case "address":
            return qsTr("A calendar that a site or a person gives you, as an address that starts with https:// or webcal://.");
        }
        return qsTr("A calendar saved as an .ics file. It is read again with the others: keep it where it is.");
    }

    // Why something did not work: a sentence, and what to do when there is something to do. `kind`: the account's.
    function reason(code: string, kind: string): string {
        switch (code) {
        case "address":
            return kind === "file" ? qsTr("This file cannot be read.") : qsTr("There is no calendar at this address. Check it and try again.");
        case "refused":
            return kind === "address" ? qsTr("The server refuses this address. Copy it again from your calendar’s settings.")
                : qsTr("The server refuses this user name or this password. Many accounts need an app password here.");
        case "unreachable":
            return qsTr("The server cannot be reached. Check the address and the connection, then try again.");
        case "unreadable":
            return qsTr("This calendar is too large or too damaged to be read.");
        case "certificate":
            return qsTr("The server does not prove who it is, so nothing was sent to it. Its certificate has to be put right there.");
        case "plain":
            return qsTr("This address is not encrypted: anyone on the network could read your password and your events. Use one that starts with https://.");
        case "nothing":
            return kind === "caldav" ? qsTr("This account has no calendar.") : qsTr("This is not a calendar.");
        case "known":
            return qsTr("This one is already in the list.");
        case "full":
            return qsTr("The list is full. Remove an account first.");
        case "vault":
            return qsTr("The Vault did not take it. Unlock the Vault and try again.");
        case "disk":
            return qsTr("Nothing could be saved. Check the free space of this computer.");
        case "program":
            return qsTr("The program that reads calendars isn’t installed.");
        }
        return qsTr("It did not work. Try again in a moment.");
    }
}
