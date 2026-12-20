/*
 * Hydrogen
 * Copyright(c) 2002-2008 by Alex >Comix< Cominu [comix@users.sourceforge.net]
 * Copyright(c) 2008-2026 The hydrogen development team [hydrogen-devel@lists.sourceforge.net]
 *
 * http://www.hydrogen-music.org
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY, without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see https://www.gnu.org/licenses
 *
 */

#include <core/Basics/Pattern.h>

#include <cassert>
#include <memory>

#include <core/Basics/Drumkit.h>
#include <core/Basics/Note.h>
#include <core/Basics/PatternList.h>
#include <core/Helpers/Filesystem.h>
#include <core/Helpers/Legacy.h>
#include <core/SoundLibrary/SoundLibraryDatabase.h>
#include <core/SoundLibrary/SoundLibraryInfo.h>

namespace H2Core
{

Pattern::Pattern()
	: m_sPath( "" ),
	  m_nVersion( 0 ),
	  m_sDrumkitName( "" ),
	  m_sAuthor( "" ),
	  m_license( License() ),
	  m_nLength( 4 * H2Core::nTicksPerQuarter ),
	  m_nDenominator( 4 ),
	  m_sName( "Pattern" ),
	  m_sInfo( "" ),
	  m_tags( QStringList() ),
	  m_bIsModified( false )
{
}

Pattern::Pattern( std::shared_ptr<Pattern> pOther )
	: m_sPath( pOther->m_sPath ),
	  m_nVersion( pOther->m_nVersion ),
	  m_sDrumkitName( pOther->m_sDrumkitName ),
	  m_sAuthor( pOther->m_sAuthor ),
	  m_license( pOther->m_license ),
	  m_nLength( pOther->getLength() ),
	  m_nDenominator( pOther->getDenominator() ),
	  m_sName( pOther->getName() ),
	  m_sInfo( pOther->getInfo() ),
	  m_tags( QStringList() ),
	  m_bIsModified( pOther->m_bIsModified )
{
	FOREACH_NOTE_CST_IT_BEGIN_END( pOther->getNotes(), it )
	{
		m_notes.insert(
			std::make_pair( it->first, std::make_shared<Note>( it->second ) )
		);
	}

	for ( const auto& ppPattern : pOther->m_virtualPatterns ) {
		m_virtualPatterns.insert( std::make_shared<Pattern>( ppPattern ) );
	}
	for ( const auto& ppPattern : pOther->m_flattenedVirtualPatterns ) {
		m_flattenedVirtualPatterns.insert( std::make_shared<Pattern>( ppPattern
		) );
	}
}

Pattern::~Pattern()
{
}

std::shared_ptr<Pattern> Pattern::from( std::shared_ptr<SoundLibraryInfo> pInfo,
										std::shared_ptr<SoundLibraryDatabase> pDB
)
{
	if ( pInfo == nullptr ) {
		return nullptr;
	}

	auto pPattern = Pattern::load( pInfo->getPath(), false, pDB );
	if ( pPattern == nullptr ) {
		ERRORLOG( QString( "Unable to load pattern from [%1]" )
					  .arg( pInfo->toQString() ) );
		return nullptr;
	}

	return pPattern;
}

std::shared_ptr<Pattern>
Pattern::load( const QString& sPatternPath, bool bSilent, std::shared_ptr<SoundLibraryDatabase> pDB )
{
	if ( !bSilent ) {
		INFOLOG( QString( "Load pattern %1" ).arg( sPatternPath ) );
	}

	if ( !Filesystem::fileReadable( sPatternPath, bSilent ) ) {
		return nullptr;
	}

	XMLDoc doc;
	if ( !doc.read( sPatternPath ) ) {
		ERRORLOG( QString( "Unable to read pattern [%1]" ).arg( sPatternPath )
		);
		return nullptr;
	}

	XMLNode rootNode = doc.firstChildElement( "drumkit_pattern" );
	if ( rootNode.isNull() ) {
		ERRORLOG( QString( "'drumkit_pattern' node not found in [%1]" )
					  .arg( sPatternPath ) );
		return nullptr;
	}

	XMLNode patternNode = rootNode.firstChildElement( "pattern" );
	if ( patternNode.isNull() ) {
		ERRORLOG(
			QString( "'pattern' node not found in [%1]" ).arg( sPatternPath )
		);
		return nullptr;
	}

	const QString sDrumkitName =
		rootNode.read_string( "drumkit_name", "", false, false, bSilent );

	auto pPattern = loadFrom(
		patternNode, sDrumkitName, nullptr, Xml::Flag::None, bSilent, pDB );
	if ( pPattern != nullptr ) {
		pPattern->setPath( sPatternPath );
	}

	return pPattern;
}

std::shared_ptr<Pattern> Pattern::loadFrom(
	const XMLNode& node,
	const QString& sDrumkitName,
	std::shared_ptr<Drumkit> pDrumkit,
	Xml::Flag flags,
	bool bSilent,
	std::shared_ptr<SoundLibraryDatabase> pDB
)
{
	auto pPattern = std::make_shared<Pattern>();
	QString sName = node.read_string( "name", "", false, false );
	if ( sName.isEmpty() ) {
		// Fall back to previous version.
		sName = node.read_string(
			"pattern_name", pPattern->getName(), false, false
		);
	}
	pPattern->setName( sName );
	pPattern->setInfo(
		node.read_string( "info", pPattern->getInfo(), false, true, bSilent )
	);
	pPattern->setLength(
		node.read_int( "size", pPattern->getLength(), false, false, bSilent )
	);
	pPattern->setDenominator( node.read_int(
		"denominator", pPattern->getDenominator(), false, false, bSilent
	) );

	pPattern->m_nVersion = node.read_int(
		"userVersion", pPattern->m_nVersion, false, false, bSilent
	);
	pPattern->m_sAuthor =
		node.read_string( "author", pPattern->m_sAuthor, false, true, bSilent );
	const License license( node.read_string(
		"license", pPattern->m_license.getLicenseString(), false, false, bSilent
	) );
	pPattern->setLicense( license );

	QStringList tags;
	const XMLNode tagsNode = node.firstChildElement( "tags" );
	if ( !tagsNode.isNull() ) {
		auto tagNode = tagsNode.firstChildElement( "tag" );
		while ( !tagNode.isNull() && !tagNode.text().isEmpty() ) {
			tags << tagNode.text();
			tagNode = tagNode.nextSiblingElement( "tag" );
		}
	}
	else {
		// Prior to version 2.0 each pattern contained one "category" instead of
		// a list of tags. For backward compatibility we will read in a possible
		// category as a tag.
		const QString sCategory =
			node.read_string( "category", "", false, true, bSilent );
		if ( !sCategory.isEmpty() && sCategory != "not_categorized" &&
			 sCategory != "unknown" ) {
			tags << sCategory;
		}
	}
	pPattern->setTags( tags );

	XMLNode note_list_node = node.firstChildElement( "noteList" );
	if ( !note_list_node.isNull() ) {
		XMLNode note_node = note_list_node.firstChildElement( "note" );
		while ( !note_node.isNull() ) {
			auto pNote = Note::loadFrom( note_node, flags, bSilent );
			assert( pNote );
			if ( pNote != nullptr &&
				 ( pNote->getInstrumentId() != Instrument::EmptyId ||
				   !pNote->getType().isEmpty() ) ) {
				pPattern->insertNote( pNote );
			}
			note_node = note_node.nextSiblingElement( "note" );
		}
	}
	else {
		// Old format < 0.9.4
		const XMLNode sequenceListNode =
			node.firstChildElement( "sequenceList" );
		XMLNode sequenceNode = sequenceListNode.firstChildElement( "sequence" );
		while ( !sequenceNode.isNull() ) {
			const XMLNode noteListNode =
				sequenceNode.firstChildElement( "noteList" );
			XMLNode noteNode = noteListNode.firstChildElement( "note" );
			while ( !noteNode.isNull() ) {
				const auto pNote = Note::loadFrom( noteNode, flags, bSilent );
				if ( pNote != nullptr ) {
					pPattern->insertNote( pNote );
				}
				noteNode = noteNode.nextSiblingElement( "note" );
			}
			sequenceNode = sequenceNode.nextSiblingElement( "sequence" );
		}
	}

	if ( flags & Xml::Flag::Ipc ) {
		// Additional members not present in .h2pattern but required for IPC.
		pPattern->setUuid( node.read_uuid( "ipc-uuid", false, false, false ) );
		pPattern->setPath(
			node.read_string( "ipc-path", "", false, true, false )
		);
		pPattern->setIsModified(
			node.read_bool( "ipc-isModified", false, false, false, false )
		);
		pPattern->setDrumkitName(
			node.read_string( "ipc-drumkitName", "", false, true, false )
		);
		if ( node.read_bool( "ipc-notesMapped", false, false, false, false ) ) {
			pPattern->mapToDrumkit( pDrumkit );
		}
	}
	else {
		pPattern->setDrumkitName( sDrumkitName );
	}

	pPattern->applyMissingTypes( pDB, pDrumkit, bSilent );

	return pPattern;
}

bool Pattern::save(
	const QString& sPatternPath,
	std::shared_ptr<Drumkit> pDrumkit,
	bool bSilent
) const
{
	if ( !bSilent ) {
		INFOLOG( QString( "Saving pattern into [%1]" ).arg( sPatternPath ) );
	}

	XMLDoc doc;
	XMLNode root = doc.set_root( "drumkit_pattern", "drumkit_pattern" );

	// For backward compatibility we will also add the name of the current
	// drumkit.
	if ( pDrumkit != nullptr ) {
		root.write_string( "drumkit_name", pDrumkit->getExportName() );
	}
	else {
		root.write_string( "drumkit_name", m_sDrumkitName );
	}
	saveTo(
		root, Instrument::EmptyId, "", Note::Pitch::Invalid,
		Xml::Flag::None, bSilent
	);
	return doc.write( sPatternPath );
}

QByteArray Pattern::toXmlBuffer( std::shared_ptr<Drumkit> pDrumkit,
								 bool bSilent ) const
{
	XMLDoc doc;
	XMLNode root = doc.set_root( "drumkit_pattern", "drumkit_pattern" );
	root.write_string( "drumkit_name",
					   pDrumkit != nullptr ? pDrumkit->getExportName()
										   : m_sDrumkitName );
	saveTo(
		root, Instrument::EmptyId, "", Note::Pitch::Invalid,
		Xml::Flag::Ipc, bSilent
	);
	return doc.toByteArray();
}

std::shared_ptr<Pattern> Pattern::fromXmlBuffer(
	const QByteArray& buffer,
	std::shared_ptr<Drumkit> pDrumkit,
	bool bSilent,
	std::shared_ptr<SoundLibraryDatabase> pDB )
{
	XMLDoc doc;
	if ( ! doc.setContent( buffer ) ) {
		ERRORLOG( "Unable to parse pattern XML buffer" );
		return nullptr;
	}
	XMLNode rootNode = doc.firstChildElement( "drumkit_pattern" );
	if ( rootNode.isNull() ) {
		ERRORLOG( "'drumkit_pattern' node not found in buffer" );
		return nullptr;
	}
	XMLNode patternNode = rootNode.firstChildElement( "pattern" );
	if ( patternNode.isNull() ) {
		ERRORLOG( "'pattern' node not found in buffer" );
		return nullptr;
	}
	const QString sDrumkitName =
		rootNode.read_string( "drumkit_name", "", false, false, bSilent );
	return loadFrom(
		patternNode, sDrumkitName, pDrumkit, Xml::Flag::Ipc, bSilent, pDB );
}

void Pattern::saveTo(
	XMLNode& node,
	Instrument::Id id,
	const Instrument::Type& sType,
	Note::Pitch pitch,
	Xml::Flag flags,
	bool bSilent
) const
{
	XMLNode pattern_node = node.createNode( "pattern" );
	pattern_node.write_int( "formatVersion", nCurrentFormatVersion );
	pattern_node.write_int( "userVersion", m_nVersion );
	pattern_node.write_string( "name", m_sName );
	pattern_node.write_string( "author", m_sAuthor );
	pattern_node.write_string( "info", m_sInfo );
	pattern_node.write_string( "license", m_license.getLicenseString() );
	pattern_node.write_int( "size", m_nLength );
	pattern_node.write_int( "denominator", m_nDenominator );

	XMLNode tagsNode = pattern_node.createNode( "tags" );
	for ( const auto& tag : m_tags ) {
		if ( !tag.isEmpty() ) {
			tagsNode.write_string( "tag", tag );
		}
	}

	XMLNode note_list_node = pattern_node.createNode( "noteList" );
	for ( auto it = m_notes.cbegin(); it != m_notes.cend(); ++it ) {
		auto pNote = it->second;
		if ( pNote != nullptr &&
			 // Optionally filter note
			 ( ( id == Instrument::EmptyId || id == pNote->getInstrumentId()
			   ) &&
			   ( sType.isEmpty() || sType == pNote->getType() ) ) &&
			 // Check whether the note corresponds to an instrument of the
			 // current kit at all.
			 ( pNote->getInstrumentId() != Instrument::EmptyId ||
			   !pNote->getType().isEmpty() ) ) {
			if ( pitch != Note::Pitch::Invalid ) {
				const auto key = pitch.toKey();
				const auto octave = pitch.toOctave();
				if ( pNote->getKey() != key || pNote->getOctave() != octave ) {
					continue;
				}
			}
			XMLNode note_node = note_list_node.createNode( "note" );
			pNote->saveTo( note_node, flags );
		}
	}

	if ( flags & Xml::Flag::Ipc ) {
		// Additional members not present in .h2pattern but required for IPC.
		pattern_node.write_uuid( "ipc-uuid", getUuid() );
		pattern_node.write_string( "ipc-path", m_sPath );
		pattern_node.write_bool( "ipc-isModified", m_bIsModified );
		pattern_node.write_string( "ipc-drumkitName", m_sDrumkitName );
		bool bNotesMapped = false;
		if ( m_notes.size() > 0 && m_notes.begin()->second != nullptr &&
			 m_notes.begin()->second->getInstrument() != nullptr ) {
			bNotesMapped = true;
		}
		pattern_node.write_bool( "ipc-notesMapped", bNotesMapped );
	}
}

float Pattern::numerator() const
{
	return static_cast<float>( m_nLength ) *
		   static_cast<float>( m_nDenominator ) /
		   ( 4 * static_cast<float>( H2Core::nTicksPerQuarter ) );
}

std::shared_ptr<Note> Pattern::findNote(
	int nPosition,
	Instrument::Id id,
	const Instrument::Type& sType,
	Note::Key key,
	Note::Octave octave
) const
{
	for ( notes_cst_it_t it = m_notes.lower_bound( nPosition );
		  it != m_notes.upper_bound( nPosition ); it++ ) {
		auto ppNote = it->second;
		assert( ppNote );
		if ( ppNote != nullptr && ppNote->getInstrumentId() == id &&
			 ppNote->getType() == sType && ppNote->getKey() == key &&
			 ppNote->getOctave() == octave ) {
			return ppNote;
		}
	}

	return nullptr;
}

std::shared_ptr<Note> Pattern::findNote( Uuid noteUuid ) const {
	for ( const auto& [ _, ppNote ] : m_notes ) {
		if ( ppNote != nullptr && ppNote->getUuid() == noteUuid ) {
			return ppNote;
		}
	}

	return nullptr;
}

std::vector<std::shared_ptr<Note>> Pattern::findNotes(
	int nPosition,
	Instrument::Id id,
	const Instrument::Type& sType
) const
{
	std::vector<std::shared_ptr<Note>> notes;
	notes_cst_it_t it;
	for ( it = m_notes.lower_bound( nPosition );
		  it != m_notes.upper_bound( nPosition ); it++ ) {
		auto ppNote = it->second;
		if ( ppNote == nullptr ) {
			assert( ppNote );
			ERRORLOG( "Invalid note" );
			continue;
		}
		if ( ppNote->getInstrumentId() == id && ppNote->getType() == sType ) {
			notes.push_back( ppNote );
		}
	}

	return notes;
}

void Pattern::removeNote( std::shared_ptr<Note> pNote )
{
	int nPos = pNote->getPosition();
	for ( notes_it_t it = m_notes.lower_bound( nPos );
		  it != m_notes.end() && it->first == nPos; ++it ) {
		if ( sameObject( it->second, pNote ) ) {
			m_notes.erase( it );
			break;
		}
	}
}

std::vector<int> Pattern::findFreePositions(
	int nStep,
	const std::function<bool( std::shared_ptr<Note> )>& isTarget
) const
{
	std::vector<int> positions;
	if ( nStep <= 0 ) {
		ERRORLOG( QString( "Invalid step [%1]" ).arg( nStep ) );
		return positions;
	}

	for ( int nnPosition = 0; nnPosition < m_nLength; nnPosition += nStep ) {
		bool bOccupied = false;
		FOREACH_NOTE_CST_IT_BOUND_LENGTH( getNotes(), it, nnPosition, this )
		{
			if ( it->second != nullptr && isTarget( it->second ) ) {
				bOccupied = true;
				break;
			}
		}
		if ( !bOccupied ) {
			positions.push_back( nnPosition );
		}
	}
	return positions;
}

bool Pattern::references( std::shared_ptr<Instrument> pInstrument ) const
{
	if ( pInstrument == nullptr ) {
		return false;
	}

	for ( const auto& [_, ppNote] : m_notes ) {
		if ( ppNote != nullptr &&
			 sameObject( ppNote->getInstrument(), pInstrument ) ) {
			return true;
		}
	}
	return false;
}

void Pattern::purgeInstrument( std::shared_ptr<Instrument> pInstrument )
{
	if ( pInstrument == nullptr ) {
		return;
	}

	for ( notes_it_t it = m_notes.begin(); it != m_notes.end(); ) {
		auto pNote = it->second;
		assert( pNote );
		if ( pNote != nullptr &&
			 sameObject( pNote->getInstrument(), pInstrument ) ) {
			m_notes.erase( it++ );
		}
		else {
			++it;
		}
	}
}

void Pattern::clear()
{
	m_notes.clear();
}

void Pattern::flattenedVirtualPatternsCompute()
{
	// m_flattenedVirtualPatterns must have been cleared before
	if ( m_flattenedVirtualPatterns.size() >= m_virtualPatterns.size() ) {
		return;
	}

	// for each virtual pattern
	for ( virtual_patterns_cst_it_t it0 = m_virtualPatterns.begin();
		  it0 != m_virtualPatterns.end(); ++it0 ) {
		// add it
		m_flattenedVirtualPatterns.insert( *it0 );
		// build it's flattened virtual patterns set
		( *it0 )->flattenedVirtualPatternsCompute();
		// for each pattern of it's flattened virtual pattern set
		for ( virtual_patterns_cst_it_t it1 =
				  ( *it0 )->getFlattenedVirtualPatterns()->begin();
			  it1 != ( *it0 )->getFlattenedVirtualPatterns()->end(); ++it1 ) {
			// add the pattern
			m_flattenedVirtualPatterns.insert( *it1 );
		}
	}
}

void Pattern::addFlattenedVirtualPatterns(
	std::shared_ptr<PatternList> pPatternList
)
{
	for ( virtual_patterns_cst_it_t it = m_flattenedVirtualPatterns.begin();
		  it != m_flattenedVirtualPatterns.end(); ++it ) {
		pPatternList->add( *it, true );
	}
}

void Pattern::removeFlattenedVirtualPatterns(
	std::shared_ptr<PatternList> pPatternList
)
{
	for ( virtual_patterns_cst_it_t it = m_flattenedVirtualPatterns.begin();
		  it != m_flattenedVirtualPatterns.end(); ++it ) {
		pPatternList->del( *it );
	}
}

int Pattern::longestVirtualPatternLength() const
{
	int nMax = m_nLength;
	for ( virtual_patterns_cst_it_t it = m_flattenedVirtualPatterns.begin();
		  it != m_flattenedVirtualPatterns.end(); ++it ) {
		if ( ( *it )->m_nLength > nMax ) {
			nMax = ( *it )->m_nLength;
		}
	}

	return nMax;
}

bool Pattern::isVirtual() const
{
	return m_flattenedVirtualPatterns.size() > 0;
}

void Pattern::applyMissingTypes(
	std::shared_ptr<SoundLibraryDatabase> pDB,
	std::shared_ptr<Drumkit> pDrumkit,
	bool bSilent
)
{
	// In case no instrument type is assigned to any of the notes contained, we
	// check whether there is a drumkit present or a .h2map file shipped with
	// the application corresponding to the name of the kit contained in the
	// pattern. Via instrument id -> instrument type mapping in there we can use
	// it as a fallback to obtain types.
	bool bMissingType = false;
	for ( const auto& [_, ppNote] : m_notes ) {
		if ( ppNote != nullptr && ppNote->getType().isEmpty() ) {
			bMissingType = true;
			break;
		}
	}

	if ( bMissingType ) {
		std::shared_ptr<DrumkitMap> pDrumkitMap;
		if ( pDrumkit != nullptr ) {
			// The provided kit has highest priority.
			pDrumkitMap = pDrumkit->toDrumkitMap();
		}
		else {
			// Otherwise we fall back to the drumkit name contained in the
			// pattern.

			// The name of a drumkit is not an unique identifier but all we can
			// work with in here (it's about loading legacy patterns after all).
			// First, we traverse the SoundLibraryDatabase and check whether
			// there is a kit present holding this name. We do multiple swipes
			// over the DB as we search in different drumkit contexts with
			// different priority. In each context, we just take the first
			// match.

			// All swipes run over a single snapshot: the fallback must not
			// mix content of different publications.
			const auto pSnapshot = pDB->getSnapshot();

			// Kits explicitly loaded by user via our API have highest priority.
			for ( const auto& [_, ppDrumkit] : pSnapshot->drumkitDatabase ) {
				if ( ppDrumkit != nullptr &&
					 ( ppDrumkit->getContext() ==
						   Filesystem::Context::SessionReadOnly ||
					   ppDrumkit->getContext() ==
						   Filesystem::Context::SessionReadWrite ) &&
					 ppDrumkit->getName() == m_sDrumkitName ) {
					pDrumkitMap = ppDrumkit->toDrumkitMap();
					break;
				}
			}
			if ( pDrumkitMap == nullptr ) {
				// Kits in folders manually added by the user have a similar
				// priority.
				for ( const auto& [_, ppDrumkit] :
					  pSnapshot->drumkitDatabase ) {
					if ( ppDrumkit != nullptr &&
						 ppDrumkit->getContext() == Filesystem::Context::Custom &&
						 ppDrumkit->getName() == m_sDrumkitName ) {
						pDrumkitMap = ppDrumkit->toDrumkitMap();
						break;
					}
				}
			}
			if ( pDrumkitMap == nullptr ) {
				// Kits in the user's drumkit folder are next.
				for ( const auto& [_, ppDrumkit] :
					  pSnapshot->drumkitDatabase ) {
					if ( ppDrumkit != nullptr &&
						 ppDrumkit->getContext() == Filesystem::Context::User &&
						 ppDrumkit->getName() == m_sDrumkitName ) {
						pDrumkitMap = ppDrumkit->toDrumkitMap();
						break;
					}
				}
			}
			if ( pDrumkitMap == nullptr ) {
				// Kits in the system's drumkit folder, which were shipped as
				// part of Hydrogen, have the lower priority.
				for ( const auto& [_, ppDrumkit] :
					  pSnapshot->drumkitDatabase ) {
					if ( ppDrumkit != nullptr &&
						 ppDrumkit->getContext() ==
							 Filesystem::Context::System &&
						 ppDrumkit->getName() == m_sDrumkitName ) {
						pDrumkitMap = ppDrumkit->toDrumkitMap();
						break;
					}
				}
			}

			if ( pDrumkitMap == nullptr ) {
				// If this still does not suffice, we check whether Hydrogen was
				// shipped with a drumkit map matching the provided name. This
				// corresponds to a kit we host on SourceForge the user has not
				// downloaded yet. We do use these .h2map files with least
				// priority since they were already applied during while loading
				// the kits above.
				const QString sMapFile =
					Filesystem::getDrumkitMap( m_sDrumkitName, bSilent );

				if ( !sMapFile.isEmpty() ) {
					// We found a matching
					pDrumkitMap = DrumkitMap::load( sMapFile, bSilent );
					if ( pDrumkitMap == nullptr ) {
						ERRORLOG(
							QString(
								"Unable to load .h2map file [%1] to replace "
								"missing Types in notes for pattern [%2]"
							)
								.arg( sMapFile )
								.arg( m_sName )
						);
					}
				}
			}
		}

		if ( pDrumkitMap != nullptr ) {
			// We do not replace any type but only set those not defined
			// yet.
			for ( const auto& [_, ppNote] : m_notes ) {
				if ( ppNote != nullptr && ppNote->getType().isEmpty() &&
					 !pDrumkitMap->getType( ppNote->getInstrumentId() )
						  .isEmpty() ) {
					ppNote->setType(
						pDrumkitMap->getType( ppNote->getInstrumentId() )
					);
				}
			}
		}
		else if ( !bSilent ) {
			INFOLOG(
				QString(
					"There are missing Types for notes in pattern [%1] and no "
					"corresponding .h2map file for registered drumkit [%2]."
				)
					.arg( m_sName )
					.arg( m_sDrumkitName )
			);
		}
	}
}

void Pattern::mapToDrumkit(
	std::shared_ptr<Drumkit> pDrumkit,
	std::shared_ptr<Drumkit> pOldDrumkit
)
{
	if ( pDrumkit == nullptr ) {
		ERRORLOG( "Invalid drumkit" );
		return;
	}

	m_sDrumkitName = pDrumkit->getName();

	std::shared_ptr<Instrument> ppInstrument;
	Instrument::Type sNewType;
	for ( auto& [_, ppNote] : m_notes ) {
		if ( ppNote != nullptr ) {
			ppInstrument = pDrumkit->mapInstrument(
				ppNote->getType(), ppNote->getInstrumentId(), pOldDrumkit,
				&sNewType
			);
			if ( ppInstrument == nullptr ) {
				INFOLOG(
					QString(
						"No instrument was found for type [%1] and ID [%2]."
					)
						.arg( ppNote->getType() )
						.arg( static_cast<int>( ppNote->getInstrumentId() ) )
				);
			}

			if ( !sNewType.isEmpty() ) {
				// The instrument type of the note was altered
				ppNote->setType( sNewType );
			}

			ppNote->mapToInstrument( ppInstrument );
		}
	}
}

std::set<Instrument::Type> Pattern::getAllTypes() const
{
	std::set<Instrument::Type> types;

	for ( const auto& [_, ppNote] : m_notes ) {
		if ( ppNote != nullptr && !ppNote->getType().isEmpty() ) {
			if ( auto search = types.find( ppNote->getType() );
				 search == types.end() ) {
				const auto [_, bSuccess] = types.insert( ppNote->getType() );
				if ( !bSuccess ) {
					WARNINGLOG( QString( "Unable to insert note type [%1]" ) );
				}
			}
		}
	}

	return types;
}

std::vector<std::shared_ptr<Note>> Pattern::getAllNotesOfType(
	const Instrument::Type& sType
) const
{
	std::vector<std::shared_ptr<Note>> notes;

	for ( const auto& [_, ppNote] : m_notes ) {
		if ( ppNote != nullptr && ppNote->getType() == sType ) {
			notes.push_back( ppNote );
		}
	}

	return notes;
}

std::set<std::shared_ptr<Pattern>>::iterator Pattern::begin()
{
	return m_flattenedVirtualPatterns.begin();
}

std::set<std::shared_ptr<Pattern>>::iterator Pattern::end()
{
	return m_flattenedVirtualPatterns.end();
}

QString Pattern::toQString( const QString& sPrefix, bool bShort ) const
{
	QString s = Base::sPrintIndention;
	QString sOutput;
	if ( !bShort ) {
		sOutput =
			QString( "%1[Pattern]\n" )
				.arg( sPrefix )
				.append( QString( "%1%2m_uuid: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( getUuid().toQString() ) )
				.append( QString( "%1%2m_sPath: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_sPath ) )
				.append( QString( "%1%2m_sName: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_sName ) )
				.append( QString( "%1%2m_nVersion: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_nVersion ) )
				.append( QString( "%1%2m_sDrumkitName: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_sDrumkitName ) )
				.append( QString( "%1%2m_sAuthor: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_sAuthor ) )
				.append( QString( "%1%2m_license: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_license.toQString( sPrefix + s, bShort ) )
				)
				.append( QString( "%1%2m_nLength: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_nLength ) )
				.append( QString( "%1%2m_nDenominator: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_nDenominator ) )
				.append( QString( "%1%2m_tags: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_tags.join( ", " ) ) )
				.append( QString( "%1%2m_sInfo: %3\n" )
							 .arg( sPrefix )
							 .arg( s )
							 .arg( m_sInfo ) )
				.append( QString( "%1%2m_notes:\n" ).arg( sPrefix ).arg( s ) );

		for ( const auto& [_, ppNote] : m_notes ) {
			if ( ppNote != nullptr ) {
				sOutput.append( QString( "%1" ).arg(
					ppNote->toQString( sPrefix + s + s, bShort )
				) );
			}
		}

		sOutput.append(
			QString( "%1%2m_virtualPatterns:\n" ).arg( sPrefix ).arg( s )
		);
		for ( auto ii : m_virtualPatterns ) {
			if ( ii != nullptr ) {
				sOutput.append( QString( "%1" ).arg(
					ii->toQString( sPrefix + s + s, bShort )
				) );
			}
		}

		sOutput.append( QString( "%1%2m_flattenedVirtualPatterns:\n" )
							.arg( sPrefix )
							.arg( s ) );
		for ( auto ii : m_flattenedVirtualPatterns ) {
			if ( ii != nullptr ) {
				sOutput.append( QString( "%1" ).arg(
					ii->toQString( sPrefix + s + s, bShort )
				) );
			}
		}
		sOutput.append( QString( "%1%2m_bIsModified: %3\n" )
							.arg( sPrefix )
							.arg( s )
							.arg( m_bIsModified ) );
	}
	else {
		sOutput =
			QString( "[Pattern]" )
				.append( QString( " m_uuid: %1" ).arg( getUuid().toQString() ) )
				.append( QString( ", m_sName: %1" ).arg( m_sName ) )
				.append( QString( ", m_sPath: %1" ).arg( m_sPath ) )
				.append( QString( ", m_nVersion: %1" ).arg( m_nVersion ) )
				.append( QString( ", m_sDrumkitName: %1" ).arg( m_sDrumkitName )
				)
				.append( QString( ", m_sAuthor: %1" ).arg( m_sAuthor ) )
				.append( QString( ", m_license: %1" )
							 .arg( m_license.toQString( sPrefix, bShort ) ) )
				.append( QString( ", m_nLength: %1" ).arg( m_nLength ) )
				.append( QString( ", m_nDenominator: %1" ).arg( m_nDenominator )
				)
				.append( QString( ", m_tags: %1" ).arg( m_tags.join( ", " ) ) )
				.append( QString( ", m_sInfo: %1" ).arg( m_sInfo ) )
				.append( QString( ", m_notes: [" ) );
		for ( const auto& [_, ppNote] : m_notes ) {
			if ( ppNote != nullptr ) {
				sOutput.append( QString( "[%1], " ).arg( ppNote->prettyName() )
				);
			}
		}
		sOutput.append( "]" );
		if ( m_virtualPatterns.size() != 0 ) {
			sOutput.append( ", m_virtualPatterns: {" );
		}
		for ( auto ii : m_virtualPatterns ) {
			if ( ii != nullptr ) {
				sOutput.append( QString( "%1" ).arg(
					ii->toQString( sPrefix + s + s, bShort )
				) );
			}
		}
		if ( m_flattenedVirtualPatterns.size() != 0 ) {
			sOutput.append( "}, m_flattenedVirtualPatterns: {" );
		}
		for ( auto ii : m_flattenedVirtualPatterns ) {
			if ( ii != nullptr ) {
				sOutput.append( QString( "%1" ).arg(
					ii->toQString( sPrefix + s + s, bShort )
				) );
			}
		}
		if ( m_flattenedVirtualPatterns.size() != 0 ) {
			sOutput.append( "}" );
		}
		sOutput.append( QString( ", m_bIsModified: %1" ).arg( m_bIsModified ) );
	}
	return sOutput;
}

};	// namespace H2Core

/* vim: set softtabstop=4 noexpandtab: */
