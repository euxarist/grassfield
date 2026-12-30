pragma Singleton
import qs.services
import QtQuick
import Quickshell
import Grassfield.Ui
import "AskService.js" as Services
import "Models.js" as Logic

// The models José answers with, and the only place that knows them (ADR-0113 D-2): the one of this computer and the services the person turned on. Search, José and
// the apps ask here which of them a text may go to, and in which words to say it; Asking.qml puts the text. What is turned off here is gone everywhere, and
// nothing else depends on it (Q-174). At rest nothing runs: `look` is asked when a surface opens.
Singleton {
    id: root

    // The person's own Ollama.
    readonly property LocalModel local: LocalModel {}
    // The services a question can be sent to (AskService.js), each off until the person turns it on.
    readonly property AskService claude: AskService {
        service: Services.SERVICES[0]
        enabled: Settings.searchAskServicesClaude
    }
    readonly property AskService codex: AskService {
        service: Services.SERVICES[1]
        enabled: Settings.searchAskServicesCodex
    }
    readonly property var services: [claude, codex]
    readonly property var ready: services.filter(s => s.ready)
    readonly property bool any: local.model !== "" || ready.length > 0
    // Not known yet: the first look is still going on.
    readonly property bool looking: local.looking || services.some(s => s.enabled && s.looking)
    // Everything that a row or a button says of the models; it changes when one of them does.
    readonly property string signature: [local.model, local.by, local.reader].concat(ready.map(s => s.service.id)).join("\n")

    function look(): void {
        local.look();
        // Off, nothing of it is asked but by Settings.
        for (const s of services)
            if (s.enabled)
                s.look();
    }

    // The service `id`, null for the model of this computer ("") and for a name that is none.
    function serviceOf(id: string): var {
        return services.find(s => s.service.id === id) ?? null;
    }

    // Whether a text of `kind` (Models.js) can go to `id` now.
    function takes(kind: string, id: string): bool {
        return Logic.allows(kind, id, local.by) && (id === "" ? local.model !== "" : serviceOf(id)?.ready === true);
    }

    // The destinations a text of `kind` can go to now: [{id, name (what the person chooses), place (where it goes, in words)}].
    function destinations(kind: string): var {
        const out = takes(kind, "") ? [{id: "", name: local.model, place: localPlace}] : [];
        return out.concat(ready.filter(s => takes(kind, s.service.id)).map(s => ({id: s.service.id, name: s.service.name, place: servicePlace(s.service)})));
    }

    // Where a text goes, in words, on everything that sends one.
    readonly property string placeWords: qsTr("On this computer, with %1", "where a question goes; %1 is a model's name")
    // A program of the person's that passes the question on, over the network perhaps: never said to be this computer.
    readonly property string passedWords: qsTr("Through %1, with %2", "where a question goes; %1 is the name of a program that passes it on, perhaps to another computer; %2 a model's name")
    readonly property string namelessWords: qsTr("Through a program that can’t be named, with %1", "where a question goes; %1 is a model's name")
    readonly property string serviceWords: qsTr("Sent to %1, with %2", "where a question goes; %1 is a company's name, %2 its model's")
    readonly property string localPlace: placeOf(local.model)

    function placeOf(name: string): string {
        const by = local.by;
        return by === "" ? placeWords.arg(name) : by === "?" ? namelessWords.arg(name) : passedWords.arg(by).arg(name);
    }

    function servicePlace(service: var): string {
        return serviceWords.arg(service.to).arg(service.name);
    }

    // Under a text that is shown whole before it leaves. `service`: an AskService, null for the model `name` of this computer.
    function unsent(service: var, name: string): string {
        return service !== null ? qsTr("%1 gets this text when you choose Send, and nothing before.", "%1: a company's name; under the text, shown whole").arg(service.service.to)
            : qsTr("%1. Nothing is sent before you choose Send.", "%1: where a question goes, for example Through ssh, with llama3.2").arg(placeOf(name));
    }

    // How an answer ended, in words, "" when there is nothing to say. `place`: where the question would go now.
    function endText(why: string, empty: bool, place: string): string {
        const told = {
            done: empty ? qsTr("The model gave no answer") : "",
            stopped: qsTr("Stopped"),
            long: empty ? qsTr("The model gave no answer") : qsTr("The answer is too long: this is its start"),
            absent: qsTr("Ollama isn’t running on this computer any more"),
            moved: qsTr("Nothing was sent, because it would go another way than it was said: %1", "%1: for example Through ssh, with llama3.2").arg(place),
            model: qsTr("This model isn’t installed any more"),
            room: qsTr("This is too long for this model"),
            memory: qsTr("There isn’t enough free memory for this model"),
            silent: qsTr("The model stopped answering"),
            cut: qsTr("The answer was interrupted")
        };
        return told[why] ?? qsTr("The model could not answer");
    }

    // The same for a question sent to a service. It says who refused, and never offers another destination.
    function serviceEndText(why: string, empty: bool, service: var): string {
        const told = {
            done: empty ? qsTr("The model gave no answer") : "",
            stopped: qsTr("Stopped"),
            long: empty ? qsTr("The model gave no answer") : qsTr("The answer is too long: this is its start"),
            absent: qsTr("%1 isn’t installed on this computer any more", "%1: a program's name").arg(service.agent),
            shim: qsTr("%1 is here only through mise or asdf now, so nothing was sent", "%1: a program's name").arg(service.agent),
            "signed-out": qsTr("%1 is signed out: sign in to it, then try again", "%1: a program's name").arg(service.agent),
            old: qsTr("This version of %1 can’t be limited to a question, so nothing was sent", "%1: a program's name").arg(service.agent),
            unbounded: qsTr("%1 could not be limited to a question, so it was stopped", "%1: a program's name").arg(service.agent),
            elsewhere: qsTr("%1 is set up to send elsewhere than to %2, so nothing was sent", "%1: a program's name; %2: a company's").arg(service.agent).arg(service.to),
            account: qsTr("%1 refused the account of %2", "%1: a company's name; %2: a program's").arg(service.to).arg(service.agent),
            limit: qsTr("Your account at %1 has reached its limit for now", "%1: a company's name").arg(service.to),
            network: qsTr("%1 could not be reached", "%1: a company's name").arg(service.to),
            timeout: qsTr("The answer took too long")
        };
        return told[why] ?? qsTr("%1 could not answer", "%1: a model's name").arg(service.name);
    }
}
