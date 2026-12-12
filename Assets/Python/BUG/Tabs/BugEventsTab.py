## BugEventsTab
##
## The events debug page: lists every EVENT_ and sets the chosen one off for the active player. The page only
## lists and sends the pick; the engine finds where the event happens and applies it (docs/plans/event-port.md).
## It shows when the Core__EventDebugPage option is on or the game is in debug mode.
from CvPythonExtensions import CyGlobalContext, CyInfo, CyMessageControl
import BugOptionsTab

GC = CyGlobalContext()
INFO = CyInfo()

g_iSelectedEvent = 0

def selectEvent(iEvent):
	global g_iSelectedEvent
	g_iSelectedEvent = iEvent

def setOffSelectedEvent():
	iPlayer = GC.getGame().getActivePlayer()
	if iPlayer < 0:
		return
	if g_iSelectedEvent < 0 or g_iSelectedEvent >= INFO.getCount("EVENT_"):
		return
	CyMessageControl().sendSetOffEvent(iPlayer, g_iSelectedEvent)


class BugEventsTab(BugOptionsTab.BugOptionsTab):
	"Events debug page"

	def __init__(self, screen):
		BugOptionsTab.BugOptionsTab.__init__(self, "Events", "Events")

	def create(self, screen):
		option = self.getOption("Core__EventDebugPage")
		bShown = GC.getGame().isDebugMode()
		if option is not None and option.getValue():
			bShown = True
		if not bShown:
			return

		self.createTab(screen)
		panel = self.createMainPanel(screen)
		column = self.addOneColumnLayout(screen, panel)

		aszEvents = []
		for iEvent in range(INFO.getCount("EVENT_")):
			aszEvents.append(INFO.getType("EVENT_", iEvent))
		if not aszEvents:
			self.addLabel(screen, column, "EventsNone", "No events are loaded.")
			return
		if g_iSelectedEvent >= len(aszEvents):
			selectEvent(0)

		row = self.name + "Row"
		screen.attachHBox(column, row)
		screen.attachDropDown(row, "EventsDropdown", "", tuple(aszEvents), self.callbackIFace, "handleBugEventsSelect", "EventsDropdown", g_iSelectedEvent)
		self.addButton(screen, row, "EventsSetOff", "handleBugEventsSetOff")
