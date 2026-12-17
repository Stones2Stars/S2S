from CvPythonExtensions import *
import CvScreenEnums
import WBPlotScreen
import WBCityEditScreen
import WBPlayerScreen
import WBTeamScreen
import WBInfoScreen

# The one data-fetching library: INFO = what an entity CARRIES, ENABLER = can I?, ENUMS = the engine
# enum vocabulary + name->id resolution. A game object's own data is asked OF THAT OBJECT --
# GC.getPlayer(i).getCity(id).getYields(), never a flat class keyed by (owner, id).
GC = CyGlobalContext()
INFO = CyInfo()
ENABLER = CyEnabler()
ENUMS = CyEnums()

# The event screen lists the EVENT_ entities and sets the chosen one off for the chosen player. Where it happens
# is the engine's to find, as for any event set off (docs/specs/triggers.md), so the screen picks no context.
iSelectedEvent = -1
iEventPlayer = -1

class WBEventScreen:

	def __init__(self, WB):
		self.WB = WB
		self.iTable_Y = 80

	def interfaceScreen(self, pPlotX):
		screen = CyGInterfaceScreen( "WBEventScreen", CvScreenEnums.WB_EVENT)

		global pPlot
		global iWidth

		pPlot = pPlotX
		iWidth = screen.getXResolution()/5 - 20

		screen.setRenderInterfaceOnly(True)
		screen.addPanel( "MainBG", u"", u"", True, False, -10, -10, screen.getXResolution() + 20, screen.getYResolution() + 20, PanelStyles.PANEL_STYLE_MAIN )
		screen.showScreen(PopupStates.POPUPSTATE_IMMEDIATE, False)

		screen.setText("PlotExit", "Background", "<font=4>" + CyTranslator().getText("TXT_WORD_EXIT", ()).upper() + "</font>", 1<<1, screen.getXResolution() - 30, screen.getYResolution() - 42, -0.1, FontTypes.TITLE_FONT, WidgetTypes.WIDGET_CLOSE_SCREEN, -1, -1 )

		screen.addDropDownBoxGFC("CurrentPage", 10, screen.getYResolution() - 42, iWidth, WidgetTypes.WIDGET_GENERAL, -1, -1, FontTypes.GAME_FONT)
		screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_WB_PLOT_DATA", ()), 0, 0, False)
		screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_CONCEPT_EVENTS", ()), 1, 1, True)
		if pPlot.isOwned():
			screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_WB_PLAYER_DATA", ()), 2, 2, False)
			screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_WB_TEAM_DATA", ()), 3, 3, False)
			if pPlot.isCity():
				screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_WB_CITY_DATA", ()), 4, 4, False)
		if pPlot.getNumUnits() > 0:
			screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_WB_UNIT_DATA", ()), 5, 5, False)
		screen.addPullDownString("CurrentPage", CyTranslator().getText("TXT_KEY_INFO_SCREEN", ()), 11, 11, False)

		global lEvents

		lEvents = []
		for i in xrange(INFO.getCount("EVENT_")):
			sEvent = INFO.getType("EVENT_", i)[6:]
			sEvent = sEvent.lower()
			sEvent = sEvent.replace("_", " ")
			sEvent = sEvent.capitalize()
			lEvents.append([sEvent, i])
		lEvents.sort()

		self.placeEventPlayers()
		self.placeEvents()

	def placeEventPlayers(self):
		screen = CyGInterfaceScreen("WBEventScreen", CvScreenEnums.WB_EVENT)
		global iEventPlayer
		iHeight = (screen.getYResolution() - self.iTable_Y - 42) / 24 * 24 + 2

		sHeader = ""
		screen.addTableControlGFC("WBEventPlayer", 2, screen.getXResolution()/5 + 10, self.iTable_Y, iWidth, iHeight, False, False, 24, 24, TableStyles.TABLE_STYLE_STANDARD)
		screen.setTableColumnHeader("WBEventPlayer", 0, "", 24)
		screen.setTableColumnHeader("WBEventPlayer", 1, "", iWidth - 24)

		for iPlayerX in xrange(GC.getMAX_PC_PLAYERS()):
			pPlayerX = GC.getPlayer(iPlayerX)
			if pPlayerX.isAlive():
				if iEventPlayer == -1:
					iEventPlayer = iPlayerX
				iRow = screen.appendTableRow("WBEventPlayer")
				sColor = CyTranslator().getText("[COLOR_WARNING_TEXT]", ())
				if iPlayerX == iEventPlayer:
					sColor = CyTranslator().getText("[COLOR_POSITIVE_TEXT]", ())
					sHeader = pPlayerX.getName()
				iCivilization = pPlayerX.getCivilizationType()
				iLeader = pPlayerX.getLeaderType()
				screen.setTableText("WBEventPlayer", 0, iRow, "", INFO.getButton("CIVILIZATION_", iCivilization), WidgetTypes.WIDGET_PYTHON, 7872, iPlayerX * 10000 + iCivilization, 1<<0 )
				screen.setTableText("WBEventPlayer", 1, iRow, "<font=3>" + sColor + pPlayerX.getName() + "</font></color>", INFO.getButton("LEADER_", iLeader), WidgetTypes.WIDGET_PYTHON, 7876, iPlayerX * 10000 + iLeader, 1<<0 )

		screen.setLabel("EventPlayerText", "Background", "<font=3b>" + sHeader + "</font>", 1<<2, screen.getXResolution() * 3/10, self.iTable_Y - 30, -0.1, FontTypes.TITLE_FONT, WidgetTypes.WIDGET_GENERAL, -1, -1 )

	def placeEvents(self):
		screen = CyGInterfaceScreen("WBEventScreen", CvScreenEnums.WB_EVENT)
		iHeight = (screen.getYResolution() - self.iTable_Y - 42) / 24 * 24 + 2
		screen.addTableControlGFC( "WBEvent", 1, 10, self.iTable_Y, iWidth, iHeight, False, False, 24, 24, TableStyles.TABLE_STYLE_STANDARD )
		screen.setTableColumnHeader( "WBEvent", 0, "", iWidth)
		sHeader = CyTranslator().getText("TXT_KEY_CONCEPT_EVENTS", ())
		screen.setLabel("EventText", "Background", "<font=3b>" + sHeader + "</font>", 1<<2, screen.getXResolution() /10, self.iTable_Y - 30, -0.1, FontTypes.TITLE_FONT, WidgetTypes.WIDGET_GENERAL, -1, -1 )

		for item in lEvents:
			iRow = screen.appendTableRow("WBEvent")
			sColor = CyTranslator().getText("[COLOR_WARNING_TEXT]", ())
			if item[1] == iSelectedEvent:
				sColor = CyTranslator().getText("[COLOR_POSITIVE_TEXT]", ())
				sHeader = item[0]
			screen.setTableText("WBEvent", 0, iRow, "<font=3>" + sColor + item[0] + "</font></color>", "", WidgetTypes.WIDGET_PYTHON, 1030, item[1], 1<<0 )
		if iSelectedEvent > -1:
			sText = "<font=4b>" + CyTranslator().getText("[COLOR_BLACK]", ()) + CyTranslator().getText("TXT_KEY_WB_TRIGGER_EVENT", (sHeader,)).upper() + "</color></font>"
			screen.setButtonGFC("TriggerEvent", sText, "", screen.getXResolution()/4, 20, screen.getXResolution()/2, 30, WidgetTypes.WIDGET_GENERAL, -1, -1, ButtonStyles.BUTTON_STYLE_CITY_MINUS)

	def getScreen(self):
		return CyGInterfaceScreen("WBEventScreen", CvScreenEnums.WB_EVENT)

	def handleInput(self, inputClass):
		screen = CyGInterfaceScreen( "WBEventScreen", CvScreenEnums.WB_EVENT)
		global iSelectedEvent
		global iEventPlayer

		if inputClass.getFunctionName() == "CurrentPage":
			iIndex = screen.getPullDownData("CurrentPage", screen.getSelectedPullDownID("CurrentPage"))
			if iIndex == 0:
				WBPlotScreen.WBPlotScreen(self.WB).interfaceScreen(pPlot)
			elif iIndex == 2:
				WBPlayerScreen.WBPlayerScreen(self.WB).interfaceScreen(pPlot.getOwner())
			elif iIndex == 3:
				WBTeamScreen.WBTeamScreen(self.WB).interfaceScreen(pPlot.getTeam())
			elif iIndex == 4:
				if pPlot.isCity():
					WBCityEditScreen.WBCityEditScreen(self.WB).interfaceScreen(pPlot.getPlotCity())
			elif iIndex == 5:
				pUnit = pPlot.getUnit(0)
				if pUnit:
					self.WB.goToSubScreen("UnitScreen", [pUnit])
			elif iIndex == 11:
				iPlayer = pPlot.getOwner()
				if iPlayer == -1:
					iPlayer = CyGame().getActivePlayer()
				WBInfoScreen.WBInfoScreen(self.WB).interfaceScreen(iPlayer)

		elif inputClass.getFunctionName() == "WBEvent":
			iSelectedEvent = inputClass.getData2()
			self.placeEvents()

		elif inputClass.getFunctionName() == "WBEventPlayer":
			if inputClass.getData1() == 7876 or inputClass.getData1() == 7872:
				iEventPlayer = inputClass.getData2() //10000
				self.placeEventPlayers()

		elif inputClass.getFunctionName() == "TriggerEvent":
			if iEventPlayer == -1 or iSelectedEvent == -1: return
			CyMessageControl().sendSetOffEvent(iEventPlayer, iSelectedEvent)
			screen.hideScreen()
		return 1

	def update(self, fDelta):
		return 1
