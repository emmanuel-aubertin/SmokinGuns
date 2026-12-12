/*
===========================================================================

Unvanquished GPL Source Code
Copyright (C) 2012 Unvanquished Developers

This file is part of the Unvanquished GPL Source Code (Unvanquished Source Code).
Adapted for Smokin' Guns in 2026: only the elements the SG menus use;
SG draws its own in-game HUD.

Unvanquished Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Unvanquished Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Unvanquished Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Unvanquished Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following the
terms and conditions of the GNU General Public License which accompanied the Unvanquished
Source Code.  If not, please request a copy in writing from id Software at the address
below.

If you have questions concerning this license or the applicable additional terms, you
may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville,
Maryland 20850 USA.

===========================================================================
*/

#include "common/Common.h"
#include "common/FileSystem.h"
#include "common/cm/cm_public.h"
#include "cg_local.h"
#include "rocket/rocket.h"
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/ElementText.h>


static void CG_GetRocketElementColor( Color::Color& color )
{
	Rocket_GetProperty( "color", &color, sizeof(Color::Color), rocketVarType_t::ROCKET_COLOR );
}

static void CG_GetRocketElementBGColor( Color::Color& bgColor )
{
	Rocket_GetProperty( "background-color", &bgColor, sizeof(Color::Color), rocketVarType_t::ROCKET_COLOR );
}

static void CG_GetRocketElementRect( rectDef_t *rect )
{
	Rocket_GetElementAbsoluteOffset( &rect->x, &rect->y );
	Rocket_GetElementDimensions( &rect->w, &rect->h );

	// Convert from absolute monitor coords to a virtual 640x480 coordinate system
	rect->x = ( rect->x / cgs.glconfig.vidWidth ) * 640;
	rect->y = ( rect->y / cgs.glconfig.vidHeight ) * 480;
	rect->w = ( rect->w / cgs.glconfig.vidWidth ) * 640;
	rect->h = ( rect->h / cgs.glconfig.vidHeight ) * 480;
}

static bool updateLanguage;
void Rocket_UpdateLanguage()
{
	updateLanguage = true;
	if ( menuContext )
		menuContext->Update();
	if ( hudContext )
		hudContext->Update();
	updateLanguage = false;
}

// Standard HTML

class LiElement : public Rml::Element
{
public:
	LiElement(const Rml::String& tag) : Rml::Element(tag) {}

private:
	void OnUpdate() override
	{
		if ( !done )
		{
			SetInnerRML( va( "<li-bullet>• </li-bullet><li-content>%s</li-content>",
				GetInnerRML().c_str() ) );
			done = true;
		}
	}

	bool done = false;
};

class WebElement : public Rml::Element
{
public:
	WebElement(const Rml::String& tag) : Rml::Element(tag) {}

private:
	const std::unordered_map<std::string, std::string> webUrls = {
		{ "bugs", "bugs.unvanquished.net" },
		{ "chat", "unvanquished.net/chat" },
		{ "download", "unvanquished.net/download" },
		{ "forums", "forums.unvanquished.net" },
		{ "wiki", "wiki.unvanquished.net" },
	};

	void OnAttributeChange( const Rml::ElementAttributes& changed_attributes ) override
	{
		Rml::Element::OnAttributeChange( changed_attributes );

		if ( changed_attributes.find( "dest" ) != changed_attributes.end() )
		{
			const Rml::String dest = GetAttribute< Rml::String >( "dest",  "" );

			if ( webUrls.find( dest ) != webUrls.end() )
			{
				SetInnerRML( webUrls.at( dest ) );
			}
			else
			{
				Log::Warn( "Unknown \"dest\" attribute in web RML tag: %s", dest );
				SetInnerRML( "⚠ BUG" );
			}
		}
	}
};

class TranslateElement : public Rml::Element
{
public:
	TranslateElement(const Rml::String& tag) : Rml::Element(tag) {}

	void InitContent(const Rml::String& content)
	{
		originalRML_ = content;
		quakeColors_ = HasAttribute( "quake" );
		FillTranslatedContent();
	}

	// The translate elements needs to be serializable in some cases. For example,
	// for some reason dropdown menus construct copies of their choices from the RML text.
	void GetRML(Rml::String& out) override
	{
		out.append("<translate");
		if (quakeColors_)
			out.append(" quake");
		out.push_back('>');
		out.append(originalRML_);
		out.append("</translate>");
	}

private:
	void FillTranslatedContent()
	{
		const char* translated = Trans_Gettext( originalRML_.c_str() );
		if ( quakeColors_ )
		{
			SetInnerRML( Rocket_QuakeToRML( translated ) );
		}
		else
		{
			SetInnerRML( translated );
		}
	}

	void OnUpdate() override
	{
		if ( updateLanguage )
			FillTranslatedContent();
	}

	Rml::String originalRML_;
	bool quakeColors_ = false; // interpret color codes + emoticons (but then not HTML!)
};

class TranslateNodeHandler : public Rml::XMLNodeHandler
{
	// Copied from XMLNodeHandlerDefault::ElementStart, which is declared in a private header
	// so I shouldn't inherit from it
	Rml::Element* DefaultElementStart(
		Rml::XMLParser* parser, const Rml::String& name, const Rml::XMLAttributes& attributes)
	{
		Rml::Element* parent = parser->GetParseFrame()->element;
		Rml::ElementPtr element = Rml::Factory::InstanceElement(parent, name, name, attributes);
		if (!element)
		{
			Log::Warn("Failed to create element for <translate>");
			return nullptr;
		}
		Rml::Element* result = parent->AppendChild(std::move(element));
		return result;
	}

	Rml::Element* ElementStart(
		Rml::XMLParser* parser, const Rml::String& name, const Rml::XMLAttributes& attributes) override
	{
		// BaseXMLParser checks for CDATAness *after* calling ElementStart, so we can do this.
		parser->RegisterCDATATag("translate");

		return DefaultElementStart(parser, name, attributes);
	}

	bool ElementData(Rml::XMLParser* parser, const Rml::String& data, Rml::XMLDataType type) override
	{
		ASSERT(dynamic_cast<TranslateElement*>(parser->GetParseFrame()->element));
		if (type != Rml::XMLDataType::CData)
			Log::Warn("unexpected argument to TranslateElement ElementData");
		TranslateElement* element = static_cast<TranslateElement*>(parser->GetParseFrame()->element);
		element->InitContent(data);
		return true;
	}

	bool ElementEnd(Rml::XMLParser*, const Rml::String&) override { return true; }
};

class HudElement : public Rml::Element
{
public:
	HudElement(const Rml::String& tag, rocketElementType_t type_, bool replacedElement) :
			Rml::Element(tag),
			type(type_),
			isReplacedElement(replacedElement) {}

	HudElement(const Rml::String& tag, rocketElementType_t type_) :
			Rml::Element(tag),
			type(type_),
			isReplacedElement(false) {}

	void OnUpdate() override
	{
		Rml::Element::OnUpdate();
		if (CG_Rocket_IsCommandAllowed(type))
		{
			DoOnUpdate();
		}
	}

	void OnRender() override
	{
		if (CG_Rocket_IsCommandAllowed(type))
		{
			DoOnRender();
			Rml::Element::OnRender();
		}
	}

	virtual void DoOnRender() {}
	virtual void DoOnUpdate() {}

	bool GetIntrinsicDimensions( Rml::Vector2f &dimension, float& /*ratio*/ ) override
	{
		if ( !isReplacedElement )
		{
			return false;
		}

		const Rml::Property *property = GetProperty( Rml::PropertyId::Width );

		// Absolute unit. We can use it as is
		if ( property->unit & Rml::Property::ABSOLUTE_UNIT )
		{
			dimensions.x = property->value.Get<float>();
		}
		else
		{
			Rml::Element *parent = GetParentNode();
			if ( parent != nullptr )
			{
				dimensions.x = ResolveNumericProperty( property, parent->GetBox().GetSize().x );
			}
		}

		property = GetProperty( Rml::PropertyId::Height );
		if ( property->unit & Rml::Property::ABSOLUTE_UNIT )
		{
			dimensions.y = property->value.Get<float>();
		}
		else
		{
			Rml::Element *parent = GetParentNode();
			if ( parent != nullptr )
			{
				dimensions.y = ResolveNumericProperty( property, parent->GetBox().GetSize().y );
			}
		}

		// Return the calculated dimensions. If this changes the size of the element, it will result in
		// a 'resize' event which is caught below and will regenerate the geometry.
		dimension = dimensions;
		return true;
	}

	void GetElementRect( rectDef_t& rect )
	{
		auto offset = GetAbsoluteOffset();
		rect.x = offset.x;
		rect.y = offset.y;
		auto size = GetBox().GetSize();
		rect.w = size.x;
		rect.h = size.y;

		// Convert from absolute monitor coords to a virtual 640x480 coordinate system
		rect.x = ( rect.x / cgs.glconfig.vidWidth ) * 640;
		rect.y = ( rect.y / cgs.glconfig.vidHeight ) * 480;
		rect.w = ( rect.w / cgs.glconfig.vidWidth ) * 640;
		rect.h = ( rect.h / cgs.glconfig.vidHeight ) * 480;
	}

	void GetColor( const Rml::String& property, Color::Color& color )
	{
		color = Color::Adapt( GetProperty<Rml::Colourb>( property ) );
	}

protected:
	Rml::Vector2f dimensions;

private:
	rocketElementType_t type;
	bool isReplacedElement;
};

class TextHudElement : public HudElement
{
public:
	TextHudElement( const Rml::String& tag, rocketElementType_t type ) :
		HudElement( tag, type )
	{
		InitializeTextElement();
	}

	TextHudElement( const Rml::String& tag, rocketElementType_t type, bool replacedElement ) :
		HudElement( tag, type, replacedElement )
	{
		InitializeTextElement();
	}

	void SetText(const Rml::String& text )
	{
		textElement->SetText( text );
	}

private:
	void InitializeTextElement()
	{
		textElement = dynamic_cast< Rml::ElementText* >( AppendChild( Rml::Factory::InstanceElement(
			this,
			"#text",
			"#text",
			Rml::XMLAttributes() ) ) );
	}

	Rml::ElementText* textElement;

};

// Live preview of the crosshair settings for the options page. The dynamic
// styles breathe in and out to show how the gap opens when you move.
class CrosshairPreviewElement : public HudElement
{
public:
	CrosshairPreviewElement( const Rml::String& tag ) :
			HudElement( tag, ELEMENT_ALL ) {}

	void DoOnRender() override
	{
		auto offset = GetAbsoluteOffset( Rml::Box::PADDING );
		auto size = GetBox().GetSize( Rml::Box::PADDING );
		float cx = offset.x + size.x * 0.5f;
		float cy = offset.y + size.y * 0.5f;
		float s = CG_CrosshairPixelScale();
		float wave = 0.5f - 0.5f * cosf( trap_Milliseconds() * ( 2.0f * M_PI / 2400.0f ) );
		vec4_t color;

		if ( !cg_drawCrosshair.integer )
		{
			return;
		}

		if ( cg_crosshairStyle.integer == CROSSHAIR_IMAGE )
		{
			int ca = std::max( 0, cg_drawCrosshair.integer ) % NUM_CROSSHAIRS;
			float w = 24.0f * cgs.glconfig.vidHeight / 480.0f;

			if ( !images[ ca ] )
			{
				images[ ca ] = trap_R_RegisterShader( va( "hud/crosshair%c", 'a' + ca ), RSF_2D );
			}
			trap_R_SetColor( nullptr );
			trap_R_DrawStretchPic( cx - w * 0.5f, cy - w * 0.5f, w, w, 0, 0, 1, 1, images[ ca ] );
			return;
		}

		CG_CrosshairColor( color );

		float extra = 0.0f;
		if ( cg_crosshairStyle.integer == CROSSHAIR_DYNAMIC )
		{
			extra = wave * 22.0f * s;
		}
		else if ( cg_crosshairStyle.integer == CROSSHAIR_SPREAD )
		{
			// roughly a revolver standing still, then walking
			extra = ( 16.0f + wave * 6.0f ) * s;
		}

		CG_DrawLineCrosshair( cx, cy, extra, color );
	}

private:
	qhandle_t images[ NUM_CROSSHAIRS ] = {};
};

// Smokin' Guns weapon selector (cg_weaponSelectStyle 1): the cgame writes
// the RML (CG_WeaponSelectRml); this only swaps it in when it changes.
class WeaponSelectElement : public HudElement
{
public:
	WeaponSelectElement( const Rml::String& tag ) :
			HudElement( tag, ELEMENT_GAME ) {}

	void DoOnUpdate() override
	{
		std::string rml;

		if ( CG_WeaponSelectRml( rml ) && rml != current )
		{
			current = rml;
			SetInnerRML( rml );
		}
	}

private:
	std::string current;
};

// A part of the modern HUD (cg_hud.cpp): the cgame builds its RML each
// frame and this swaps it in when it changes.
template<bool ( *build )( std::string & )>
class SgHudElement : public HudElement
{
public:
	SgHudElement( const Rml::String& tag ) :
			HudElement( tag, ELEMENT_GAME ) {}

	void DoOnUpdate() override
	{
		std::string rml;

		if ( build( rml ) && rml != current )
		{
			current = rml;
			SetInnerRML( rml );
		}
	}

private:
	std::string current;
};

// Smokin' Guns: <itemprice item="classname"/>, the item's price as the
// server sent it (CS_ITEM_PRICES), "$15"
class ItemPriceElement : public HudElement
{
public:
	ItemPriceElement( const Rml::String& tag ) : HudElement( tag, ELEMENT_ALL ) {}

	void DoOnUpdate() override
	{
		const gitem_t *item = BG_FindItemForClassname( GetAttribute< Rml::String >( "item", "" ).c_str() );
		int price = item ? item->prize : -1;

		if ( price != shown )
		{
			shown = price;
			SetInnerRML( price >= 0 ? va( "$%d", price ) : "" );
		}
	}

private:
	int shown = -2;
};

class LevelshotElement : public HudElement
{
public:
	LevelshotElement( const Rml::String& tag ) :
			HudElement( tag, ELEMENT_ALL ), mapIndex_( -1 ) {}

	void DoOnUpdate() override
	{
		if ( rocketInfo.data.mapIndex < 0 ||
		     static_cast<size_t>( rocketInfo.data.mapIndex ) >= rocketInfo.data.mapList.size() )
		{
			Clear();
			return;
		}

		if ( mapIndex_ != rocketInfo.data.mapIndex )
		{
			mapIndex_ = rocketInfo.data.mapIndex;
			std::error_code ignored;
			const std::string& mapName = rocketInfo.data.mapList[ mapIndex_ ].mapLoadName;
			const FS::PakInfo &pak = *FS::FindPak( "map-" + mapName );
			FS::PakPath::LoadPakPrefix( pak, Str::Format( "meta/%s/", mapName ), ignored );
			// Unfortunately this spams the console with a 2nd "Loading pak" message
			FS::PakPath::LoadPakPrefix( pak, "levelshots/", ignored );
			SetInnerRML( Str::Format( "<img class='levelshot' src='/$levelshot/%s' />", mapName ) );
		}
	}

private:
	void Clear()
	{
		if ( mapIndex_ != -1)
		{
			mapIndex_ = -1;
			SetInnerRML("");
		}
	}

	int mapIndex_;
};

class LevelshotLoadingElement : public HudElement
{
public:
	LevelshotLoadingElement( const Rml::String& tag ) :
			HudElement( tag, ELEMENT_ALL ), map_("") {}

	void DoOnUpdate() override
	{
		if ( rocketInfo.cstate.connState < connstate_t::CA_LOADING )
		{
			Clear();
			return;
		}

		const char *newMap = Info_ValueForKey( CG_ConfigString( CS_SERVERINFO ), "mapname" );
		if ( map_ != newMap )
		{
			map_ = newMap;
			SetInnerRML( Str::Format( "<img src='/$levelshot/%s' />", newMap ) );
		}
	}

private:
	void Clear()
	{
		if ( !map_.empty() )
		{
			map_ = "";
			SetInnerRML( "" );
		}
	}

	Rml::String map_;
};

class TimerElement : public TextHudElement
{
public:
	TimerElement( const Rml::String& tag ) :
			TextHudElement( tag, ELEMENT_GAME ),
			mins_( 0 ),
			seconds_( 0 ),
			tens_( 0 ) {}

	void DoOnUpdate() override
	{
		int   mins, seconds, tens;
		int   msec;

		// Always shown: the scoreboard is the only menu with a timer
		msec = cg.time - cgs.levelStartTime;

		seconds = msec / 1000;
		mins = seconds / 60;
		seconds -= mins * 60;
		tens = seconds / 10;
		seconds -= tens * 10;

		if ( seconds_ != seconds || mins != mins_ || tens != tens_ )
		{
			SetText( va( "%d:%d%d", mins, tens, seconds ) );
			seconds_ = seconds;
			mins_ = mins;
			tens_ = tens;
		}
	}

private:
	int mins_;
	int seconds_;
	int tens_;

};

class PlayerCountElement : public TextHudElement
{
public:
	PlayerCountElement( const Rml::String& tag ) :
			TextHudElement( tag, ELEMENT_GAME )
			{}

	void DoOnUpdate() override
	{
		// team="lawmen", "outlaws", "players" or "spectators", as in the
		// scoreboard's playerList tables
		std::string teamname = GetAttribute< Rml::String >( "team", "" );
		int count = 0;

		for ( int i = 0; i < cg.numScores; i++ )
		{
			const score_t *score = &cg.scores[ i ];
			const char *table;

			switch ( score->team )
			{
				case TEAM_RED:
				case TEAM_RED_SPECTATOR:
					table = "lawmen";
					break;
				case TEAM_BLUE:
				case TEAM_BLUE_SPECTATOR:
					table = "outlaws";
					break;
				case TEAM_FREE:
					table = score->realspec ? "spectators" : "players";
					break;
				default:
					table = "spectators";
					break;
			}

			if ( teamname == table )
			{
				count++;
			}
		}

		SetText( va( "%d", count ) );
	}
};

static void CG_Rocket_DrawConnectText()
{
	char       rml[ MAX_STRING_CHARS ];
	const char *s;

	if ( !Q_stricmp( rocketInfo.cstate.servername, "localhost" ) )
	{
		Q_strncpyz( rml, "Starting up…", sizeof( rml ) );
	}

	else
	{
		Q_strncpyz( rml, va( "Connecting to %s <br/>", rocketInfo.cstate.servername ), sizeof( rml ) );
	}

	if ( rocketInfo.cstate.connState < connstate_t::CA_CONNECTED && *rocketInfo.cstate.messageString )
	{
		Q_strcat( rml, sizeof( rml ), "<br />" );
		Q_strcat( rml, sizeof( rml ), rocketInfo.cstate.messageString );
	}

	switch ( rocketInfo.cstate.connState )
	{
		case connstate_t::CA_CONNECTING:
			s = va( _( "Awaiting connection…%i" ), rocketInfo.cstate.connectPacketCount );
			break;

		case connstate_t::CA_CHALLENGING:
			s = va( _( "Awaiting challenge…%i" ), rocketInfo.cstate.connectPacketCount );
			break;

		case connstate_t::CA_CONNECTED:
			s = _( "Awaiting gamestate…" );
		break;

		case connstate_t::CA_LOADING:
			return;

		case connstate_t::CA_PRIMED:
			return;

		default:
			return;
	}

	Q_strcat( rml, sizeof( rml ), s );

	Rocket_SetInnerRMLRaw( rml );
}

static Cvar::Cvar<int> cg_drawClock( "cg_drawClock", "show the time in the menus: 1 = 12-hour, 2 = 24-hour", Cvar::NONE, 0 );

static void CG_ReadableSize( char *buf, int bufsize, int value )
{
	if ( value > 1024 * 1024 * 1024 )
	{
		Com_sprintf( buf, bufsize, "%d", value / ( 1024 * 1024 * 1024 ) );
		Com_sprintf( buf + strlen( buf ), bufsize - strlen( buf ), ".%02d GB",
			     ( value % ( 1024 * 1024 * 1024 ) ) * 100 / ( 1024 * 1024 * 1024 ) );
	}
	else if ( value > 1024 * 1024 )
	{
		Com_sprintf( buf, bufsize, "%d", value / ( 1024 * 1024 ) );
		Com_sprintf( buf + strlen( buf ), bufsize - strlen( buf ), ".%02d MB",
			     ( value % ( 1024 * 1024 ) ) * 100 / ( 1024 * 1024 ) );
	}
	else if ( value > 1024 )
	{
		Com_sprintf( buf, bufsize, "%d KB", value / 1024 );
	}
	else
	{
		Com_sprintf( buf, bufsize, "%d bytes", value );
	}
}

static void CG_PrintTime( char *buf, int bufsize, int time )
{
	time /= 1000; // change to seconds

	if ( time > 3600 )
	{
		Com_sprintf( buf, bufsize, "%d hr %d min", time / 3600, ( time % 3600 ) / 60 );
	}
	else if ( time > 60 )
	{
		Com_sprintf( buf, bufsize, "%d min %d sec", time / 60, time % 60 );
	}
	else
	{
		Com_sprintf( buf, bufsize, "%d sec", time );
	}
}

static void CG_Rocket_DrawClock()
{
	char    *s;

	if ( !cg_drawClock.Get() )
	{
		Rocket_SetInnerRMLRaw( "" );
		return;
	}

	time_t now = time( nullptr );
	struct tm qt = *localtime( &now );

	if ( cg_drawClock.Get() == 2 )
	{
		s = va( "%02d%s%02d", qt.tm_hour, ( qt.tm_sec % 2 ) ? ":" : " ",
				qt.tm_min );
	}

	else
	{
		const char *pm = "am";
		int  h = qt.tm_hour;

		if ( h == 0 )
		{
			h = 12;
		}

		else if ( h == 12 )
		{
			pm = "pm";
		}

		else if ( h > 12 )
		{
			h -= 12;
			pm = "pm";
		}

		s = va( "%d%s%02d%s", h, ( qt.tm_sec % 2 ) ? ":" : " ", qt.tm_min, pm );
	}

	Rocket_SetInnerRMLRaw( s );
}

static void CG_Rocket_DrawVersion()
{
	Rocket_SetInnerPlainText( PRODUCT_VERSION );
}

static void CG_Rocket_DrawProgressValue()
{
	const char *src = CG_Rocket_GetAttribute( "src" );
	if ( *src )
	{
		float value = CG_Rocket_ProgressBarValue( src );
		Rocket_SetInnerRMLRaw( va( "%d%%", (int) ( value * 100 ) ) );
	}
}

static void CG_Rocket_DrawLoadingText()
{
	Rocket_SetInnerPlainText( rocketInfo.loadingText );
}

static void CG_Rocket_DrawLevelAuthors()
{
	// SG maps carry no author information
	Rocket_SetInnerQuake( "" );
}

static void CG_Rocket_DrawLevelName()
{
	// The map's long name (worldspawn "message"), else its file name
	const char *name = CG_ConfigString( CS_MESSAGE );
	Rocket_SetInnerQuake( *name ? name : cgs.mapname );
}

static void CG_Rocket_DrawMOTD()
{
	const char *s;
	char       parsed[ MAX_STRING_CHARS ];

	s = CG_ConfigString( CS_MOTD );
	Q_ParseNewlines( parsed, s, sizeof( parsed ) );
	Rocket_SetInnerQuake( parsed );
}

static void CG_Rocket_DrawHostname()
{
	const char *info;
	info = CG_ConfigString( CS_SERVERINFO );
	Rocket_SetInnerQuake( Info_ValueForKey( info, "sv_hostname" ) );
}

static void CG_Rocket_DrawDownloadName()
{
	char downloadName[ MAX_STRING_CHARS ];

	trap_Cvar_VariableStringBuffer( "cl_downloadName", downloadName, sizeof( downloadName ) );

	if ( Q_stricmp( downloadName, rocketInfo.downloadName ) )
	{
		Q_strncpyz( rocketInfo.downloadName, downloadName, sizeof( rocketInfo.downloadName ) );
		Rocket_SetInnerPlainText( rocketInfo.downloadName );
	}
}

static void CG_Rocket_DrawDownloadTime()
{
	float downloadSize = trap_Cvar_VariableValue( "cl_downloadSize" );
	float downloadCount = trap_Cvar_VariableValue( "cl_downloadCount" );
	float downloadTime = trap_Cvar_VariableValue( "cl_downloadTime" );
	int xferRate;

	if ( !*rocketInfo.downloadName )
	{
		Rocket_SetInnerRMLRaw( "" );
		return;
	}

	float downloadTimeDelta = ( rocketInfo.realtime - downloadTime ) / 1000;

	if ( downloadTimeDelta != 0.0F )
	{
		xferRate = downloadCount / downloadTimeDelta;
	}
	else
	{
		xferRate = 0;
	}

	if ( xferRate && downloadSize )
	{
		char dlTimeBuf[ MAX_STRING_CHARS ];
		int n = downloadSize / xferRate; // estimated time for entire d/l in secs

		// We do it in K (/1024) because we'd overflow around 4MB
		CG_PrintTime( dlTimeBuf, sizeof dlTimeBuf,
				  ( n - ( ( ( downloadCount / 1024 ) * n ) / ( downloadSize / 1024 ) ) ) * 1000 );
		Rocket_SetInnerPlainText( dlTimeBuf );
	}
	else
	{
		Rocket_SetInnerPlainText( _( "estimating" ) );
	}
}

static void CG_Rocket_DrawDownloadTotalSize()
{
	char totalSizeBuf[ MAX_STRING_CHARS ];
	float downloadSize = trap_Cvar_VariableValue( "cl_downloadSize" );

	if ( !*rocketInfo.downloadName )
	{
		Rocket_SetInnerRMLRaw( "" );
		return;
	}

	CG_ReadableSize( totalSizeBuf,  sizeof totalSizeBuf,  downloadSize );

	Rocket_SetInnerPlainText( totalSizeBuf );
}

static void CG_Rocket_DrawDownloadSpeed()
{
	char xferRateBuf[ MAX_STRING_CHARS ];
	float downloadCount = trap_Cvar_VariableValue( "cl_downloadCount" );
	float downloadTime = trap_Cvar_VariableValue( "cl_downloadTime" );
	int xferRate;

	if ( !*rocketInfo.downloadName )
	{
		Rocket_SetInnerRMLRaw ( "" );
		return;
	}

	float downloadTimeDelta = ( rocketInfo.realtime - downloadTime ) / 1000;

	if ( downloadTimeDelta != 0.0F )
	{
		xferRate = downloadCount / downloadTimeDelta;
		CG_ReadableSize( xferRateBuf, sizeof xferRateBuf, xferRate );
		Rocket_SetInnerPlainText( va( "%s/Sec", xferRateBuf ) );
	}
	else
	{
		xferRate = 0;
		Rocket_SetInnerPlainText( "0 KB/Sec" );
	}
}

static const elementRenderCmd_t elementRenderCmdList[] =
{
	{ "clock", &CG_Rocket_DrawClock, nullptr, ELEMENT_ALL },
	{ "connecting", &CG_Rocket_DrawConnectText, nullptr, ELEMENT_ALL },
	{ "downloadName", &CG_Rocket_DrawDownloadName, nullptr, ELEMENT_ALL },
	{ "downloadSpeed", &CG_Rocket_DrawDownloadSpeed, nullptr, ELEMENT_ALL },
	{ "downloadTime", &CG_Rocket_DrawDownloadTime, nullptr, ELEMENT_ALL },
	{ "downloadTotalSize", &CG_Rocket_DrawDownloadTotalSize, nullptr, ELEMENT_ALL },
	{ "hostname", &CG_Rocket_DrawHostname, nullptr, ELEMENT_ALL },
	{ "levelauthors", &CG_Rocket_DrawLevelAuthors, nullptr, ELEMENT_ALL },
	{ "levelname", &CG_Rocket_DrawLevelName, nullptr, ELEMENT_ALL },
	{ "loadingText", &CG_Rocket_DrawLoadingText, nullptr, ELEMENT_ALL },
	{ "motd", &CG_Rocket_DrawMOTD, nullptr, ELEMENT_ALL },
	{ "progress_value", &CG_Rocket_DrawProgressValue, nullptr, ELEMENT_ALL },
	{ "version", &CG_Rocket_DrawVersion, nullptr, ELEMENT_ALL },
};

static const size_t elementRenderCmdListCount = ARRAY_LEN( elementRenderCmdList );

static int elementRenderCmdCmp( const void *a, const void *b )
{
	return Q_stricmp( ( const char * ) a, ( ( elementRenderCmd_t * ) b )->name );
}

void CG_Rocket_UpdateElement( const char *tag )
{
	auto *cmd = ( elementRenderCmd_t * ) bsearch( tag, elementRenderCmdList, elementRenderCmdListCount, sizeof( elementRenderCmd_t ), elementRenderCmdCmp );

	if ( cmd && cmd->update && CG_Rocket_IsCommandAllowed( cmd->type ) )
	{
		cmd->update();
	}
}

void CG_Rocket_RenderElement( const char *tag )
{
	auto *cmd = ( elementRenderCmd_t * ) bsearch( tag, elementRenderCmdList, elementRenderCmdListCount, sizeof( elementRenderCmd_t ), elementRenderCmdCmp );

	if ( cmd && cmd->render && CG_Rocket_IsCommandAllowed( cmd->type ) )
	{
		cmd->render();
	}
}

void CG_Rocket_RegisterElements()
{
	Rml::XMLParser::RegisterNodeHandler("translate", Rml::MakeShared<TranslateNodeHandler>());

	for ( unsigned i = 0; i < elementRenderCmdListCount; i++ )
	{
		//Check that the commands are in increasing order so that it can be used by bsearch
		if ( i != 0 && Q_stricmp( elementRenderCmdList[ i - 1 ].name, elementRenderCmdList[ i ].name ) > 0 )
		{
			Log::Warn( "CGame elementRenderCmdList is in the wrong order for %s and %s", elementRenderCmdList[i - 1].name, elementRenderCmdList[ i ].name );
		}

		Rocket_RegisterElement( elementRenderCmdList[ i ].name );
	}

	// Standard HTML
	RegisterElement<LiElement>( "li" );

	// Game-specific RML used by the Smokin' Guns menus
	RegisterElement<TimerElement>( "timer" );
	RegisterElement<LevelshotElement>( "levelshot" );
	RegisterElement<LevelshotLoadingElement>( "levelshot_loading" );
	RegisterElement<WebElement>( "web" );
	RegisterElement<CrosshairPreviewElement>( "crosshair_preview" );
	RegisterElement<WeaponSelectElement>( "sg_weaponselect" );
	RegisterElement<SgHudElement<CG_HudVitalsRml>>( "sg_hudvitals" );
	RegisterElement<ItemPriceElement>( "itemprice" );
	RegisterElement<SgHudElement<CG_HudAmmoRml>>( "sg_hudammo" );
	RegisterElement<SgHudElement<CG_HudScoreRml>>( "sg_hudscore" );
	RegisterElement<SgHudElement<CG_HudKillFeedRml>>( "sg_hudkills" );
	RegisterElement<SgHudElement<CG_HudHitsRml>>( "sg_hudhits" );
	RegisterElement<SgHudElement<CG_HudChatRml>>( "sg_hudchat" );
	RegisterElement<SgHudElement<CG_HudPerfRml>>( "sg_hudperf" );
	RegisterElement<SgHudElement<CG_HudMessagesRml>>( "sg_hudmsg" );
	RegisterElement<TranslateElement>( "translate" );
	RegisterElement<PlayerCountElement>( "playerCount" );
}
