pragma ComponentBehavior: Bound
import qs.widgets
import qs.services
import QtQuick
import Grassfield.Ui
import "../../Calendar.js" as CalendarMath
import "../../../services/AgendaLogic.js" as AgendaLogic

// Calendar widget (UI audit 2026-12-09, 5.3; owner decision Q-35: Grassfield's own composition): today's day as the
// widgets say a day (the weekday in the accent ink of the Mist, the date as a figure, the month and year under it, as the
// Clock widget), and today marked in its week by the horizon line, the Dock's form
// (cahier des charges R-4.2.6; no window wears one, Q-44): a short line of colors.accentLine under today's date, which is also set in the title
// weight (a shape and a weight, never colour alone). Small: the day, and at its foot the strip of this week's seven dates.
// Medium: the day at the left; right of it the month, the week of today on a row plate (the row role of docs/design-system.md
// section 6.1), the other weeks bare, days of the neighbouring months not drawn. Large: the month and year over the same
// month, full width, with the months before and after at its title, and under it what is left of today when an account's agenda is read
// (docs/specs/agenda.md). A day that holds an event or a task has a dot at its number's shoulder; a click on it opens the day (its events, its
// tasks, a field to add one). The first weekday comes from Settings > General > Language & Region (region.firstDayOfWeek, else the
// formats'). Texts go through qsTranslate with this file's context, as the Clock does.
WidgetBase {
    id: root

    readonly property date now: FixedTime.date(clock.date)
    // The formats (region.formats) are Qt.locale() once the Translator applied them; reading the key here re-evaluates the
    // binding when they change.
    readonly property int firstDay: CalendarMath.firstDay(Settings.regionFirstDayOfWeek, Settings.regionFormats !== "auto" ? Qt.locale(Settings.regionFormats).firstDayOfWeek : Qt.locale().firstDayOfWeek)
    readonly property bool acts: !root.preview
    // The month shown: today's, or one the person went to (large), which goes back to today's when the widget is not in view any more.
    property int away: 0
    onActiveChanged: if (!root.active)
        root.away = 0
    readonly property string thisMonth: AgendaLogic.monthOf(root.now)
    readonly property string shownMonth: AgendaLogic.plusMonths(root.thisMonth, root.away)
    readonly property date shownDate: root.away === 0 ? root.now : new Date(root.shownMonth + "-01T12:00:00")
    onShownMonthChanged: root.read()
    Component.onCompleted: root.read()
    function read(): void {
        if (root.active && root.acts)
            Agenda.ask(root.shownMonth);
    }
    function dayOf(number: int): string {
        return root.shownMonth + "-" + String(number).padStart(2, "0");
    }
    function openDay(day: string, item: Item): void {
        const p = item.mapToItem(root, 0, item.height);
        root.editorRequested("day", day, p.x, p.y);
    }
    // What is left of today, for the foot of the tile: as many as it holds.
    readonly property var rest: Agenda.rest.slice(0, root.isLarge ? Tokens.widgetCalendarEvents : 1)

    opens: root.isSmall
    opensByKey: true
    onOpenRequested: root.editorRequested("day", Agenda.today, root.padding, root.padding)

    readonly property var weeks: CalendarMath.monthGrid(shownDate.getFullYear(), shownDate.getMonth(), firstDay)
    readonly property var order: CalendarMath.weekdayOrder(firstDay)
    readonly property string monthText: Qt.locale().toString(shownDate, "MMMM yyyy")
    // The row of the month that holds today, and that week's seven cells.
    readonly property int todayWeek: root.away !== 0 ? -1 : root.weeks.findIndex(week => week.some(cell => cell.inMonth && cell.day === root.now.getDate()))
    readonly property var thisWeek: root.todayWeek >= 0 ? root.weeks[root.todayWeek] : []
    // The day's column, left of the month (medium) or the whole tile (small).
    readonly property real dayWidth: root.isMedium ? Math.min(root.width * Tokens.widgetDateColumnRatio, Tokens.widgetCell - root.padding) : root.width - 2 * root.padding

    WallClock {
        id: clock
        enabled: root.active
    }

    Accessible.role: Accessible.StaticText
    Accessible.name: qsTranslate("Calendar", "Calendar, %1").arg(Qt.locale().toString(now, Qt.locale().dateFormat(Locale.LongFormat))) + root.rest.map(e => ", " + Agenda.hoursText(e) + " " + Agenda.titleOf(e)).join("")

    // One date of a week: its number, today in the title weight over the horizon line.
    component DayCell: Item {
        id: cell

        property var cellData: ({day: 0, inMonth: false})
        // A day of a neighbouring month is drawn in the secondary colour (the week strip) or not at all (the month).
        property bool showOther: false
        property real size: Tokens.typographyCaptionSize
        readonly property bool today: root.away === 0 && cell.cellData.inMonth && cell.cellData.day === root.now.getDate()
        readonly property string day: cell.cellData.inMonth ? root.dayOf(cell.cellData.day) : ""
        readonly property int things: cell.day === "" || root.preview ? 0 : Agenda.on(cell.day).length + Tasks.on(cell.day).filter(t => t.done === 0).length

        WidgetLabel {
            id: number
            anchors.centerIn: parent
            visible: cell.cellData.inMonth || cell.showOther
            text: String(cell.cellData.day)
            size: cell.size
            elide: Text.ElideNone
            font.features: {"tnum": 1}
            font.weight: cell.today ? Tokens.typographyTitleWeight : Tokens.typographyMenuWeight
            color: cell.cellData.inMonth ? Appearance.colors.text : Appearance.colors.textSecondary
        }

        Rectangle {
            objectName: "todayLine"
            visible: cell.today
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: number.bottom
            width: Math.max(number.contentWidth, cell.width / 2)
            height: Tokens.windowActiveLineHeight
            radius: height / 2
            color: Appearance.colors.accentLine
        }

        // The day holds something: a dot at the number's shoulder, apart from today's line.
        Rectangle {
            objectName: "dayDot"
            visible: cell.things > 0
            anchors.left: number.right
            anchors.leftMargin: (number.contentWidth - number.width) / 2 + 1
            y: number.y
            width: Tokens.widgetCalendarDotSize
            height: width
            radius: height / 2
            color: cell.today ? Appearance.colors.text : Appearance.colors.textSecondary
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.acts && !root.isSmall && cell.day !== ""
            visible: enabled
            Accessible.role: Accessible.Button  // button-ok: a date of the month, which opens the day
            Accessible.name: enabled ? Qt.locale().toString(new Date(cell.day + "T12:00:00"), Qt.locale().dateFormat(Locale.LongFormat)) + (cell.things === 0 ? "" : ", " + (cell.things === 1 ? qsTranslate("Calendar", "1 thing") : qsTranslate("Calendar", "%1 things").arg(cell.things))) : ""
            Accessible.onPressAction: root.openDay(cell.day, cell)
            onClicked: root.openDay(cell.day, cell)
        }
    }

    // Small and medium: the day.
    Column {
        visible: !root.isLarge
        x: root.padding
        y: root.padding
        width: root.dayWidth
        spacing: 0

        WidgetLabel {
            width: parent.width
            text: Qt.locale().toString(root.now, "dddd")
            color: Appearance.colors.accentGlass
            size: Tokens.typographyHeadlineSize
            font.weight: Tokens.typographyTitleWeight
        }

        WidgetLabel {
            objectName: "calendarDay"
            width: parent.width
            text: String(root.now.getDate())
            size: Tokens.widgetBigSize
            font.weight: Tokens.typographyMenuWeight
            font.features: {"tnum": 1}
        }

        // The month with its year; the month alone where both have no room (a larger text size).
        TextMetrics {
            id: monthMetrics
            font: monthLabel.font
            text: root.monthText
        }

        WidgetLabel {
            id: monthLabel
            width: parent.width
            text: root.isSmall || Math.ceil(monthMetrics.advanceWidth) > width ? Qt.locale().toString(root.now, "MMMM") : root.monthText
            size: Tokens.typographyCalloutSize
            color: Appearance.colors.textSecondary
        }
    }

    // Medium: the next thing of today, under the day.
    Column {
        objectName: "nextEvent"
        visible: root.isMedium && root.rest.length > 0 && !root.preview
        x: root.padding
        y: root.height - root.padding - height
        width: root.dayWidth

        WidgetLabel {
            width: parent.width
            text: root.rest.length > 0 ? Agenda.titleOf(root.rest[0]) : ""
            size: Tokens.typographyCaptionSize
        }

        WidgetLabel {
            width: parent.width
            text: root.rest.length > 0 ? Agenda.hoursText(root.rest[0]) : ""
            size: Tokens.typographyCaptionSize
            font.features: {"tnum": 1}
            color: Appearance.colors.textSecondary
        }
    }

    // Small: this week's seven dates along the foot of the tile.
    Row {
        objectName: "weekStrip"
        visible: root.isSmall
        x: root.padding
        y: root.height - root.padding - height
        width: root.width - 2 * root.padding
        height: Tokens.typographyCaptionSize * 2

        Repeater {
            model: root.isSmall ? root.thisWeek : []

            DayCell {
                required property var modelData

                width: parent.width / 7
                height: parent.height
                cellData: modelData
                showOther: true
            }
        }
    }

    // Medium and large: the month.
    Item {
        id: month

        visible: !root.isSmall
        x: root.isLarge ? root.padding : root.padding + root.dayWidth + root.padding
        y: root.padding
        width: root.width - x - root.padding
        height: root.height - 2 * root.padding - (todayList.visible ? todayList.height + Tokens.spacingSm : 0)

        Row {
            id: steps
            visible: root.isLarge
            anchors.right: parent.right
            anchors.verticalCenter: title.verticalCenter

            Repeater {
                model: [{by: -1, nav: "back", name: qsTranslate("Calendar", "Previous month")}, {by: 1, nav: "forward", name: qsTranslate("Calendar", "Next month")}]

                ToolButton {
                    required property var modelData

                    compact: true
                    dimsWithWindow: false
                    enabled: root.acts
                    navigation: modelData.nav
                    accessibleName: modelData.name
                    onClicked: root.away += modelData.by
                }
            }
        }

        WidgetLabel {
            id: title
            visible: root.isLarge
            width: steps.x - Tokens.spacingSm
            text: root.monthText
            size: Tokens.typographyHeadlineSize
            font.weight: Tokens.typographyTitleWeight
        }

        Item {
            id: grid

            // Six rows of weeks at most, under the weekday initials: the grid keeps its height whatever the month.
            readonly property real cellW: width / 7
            readonly property real cellH: height / 7

            y: title.visible ? title.height + Tokens.spacingSm : 0
            width: parent.width
            height: parent.height - y

            Row {
                Repeater {
                    model: root.order

                    WidgetLabel {
                        required property int modelData

                        width: grid.cellW
                        height: grid.cellH
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: Qt.locale().dayName(modelData, Locale.NarrowFormat)
                        color: Appearance.colors.textSecondary
                        size: Tokens.typographyCaptionSize
                    }
                }
            }

            // The week of today on a row plate, behind its dates.
            Rectangle {
                objectName: "todayWeekPlate"
                visible: root.todayWeek >= 0
                y: (root.todayWeek + 1) * grid.cellH
                width: grid.width
                height: grid.cellH
                radius: Tokens.radiusHighlight
                color: Appearance.withAlpha(Appearance.colors.fill, Tokens.materialFillOpacity)
            }

            Repeater {
                model: root.weeks.length

                Row {
                    id: week

                    required property int index

                    y: (week.index + 1) * grid.cellH

                    Repeater {
                        model: root.weeks[week.index]

                        DayCell {
                            required property var modelData

                            width: grid.cellW
                            height: grid.cellH
                            cellData: modelData
                        }
                    }
                }
            }
        }
    }

    // Large: what is left of today, under the month.
    Column {
        id: todayList
        objectName: "todayList"
        visible: root.isLarge && root.rest.length > 0 && !root.preview
        x: root.padding
        y: root.height - root.padding - height
        width: root.width - 2 * root.padding
        spacing: Tokens.spacingXs

        Repeater {
            model: todayList.visible ? root.rest : []

            EventRow {
                required property var modelData

                width: todayList.width
                event: modelData
                acts: root.acts
            }
        }
    }
}
