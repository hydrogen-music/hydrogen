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

#ifndef H2C_PATTERN_H
#define H2C_PATTERN_H

#include <functional>
#include <memory>
#include <set>
#include <vector>

#include <core/Basics/DrumkitMap.h>
#include <core/Basics/Instrument.h>
#include <core/Basics/Note.h>
#include <core/Helpers/Xml.h>
#include <core/License.h>
#include <core/Object.h>

namespace H2Core {

class Drumkit;
class XMLNode;
class InstrumentList;
class PatternList;
class SoundLibraryDatabase;
class SoundLibraryInfo;

/**
Pattern class is a Note container
*/
/** \ingroup docCore docDataStructure */
class Pattern : public H2Core::Object<Pattern> {
	H2_OBJECT( Pattern )
   public:
	///< multimap note type
	typedef std::multimap<int, std::shared_ptr<Note>> notes_t;
	///< multimap note iterator type
	typedef notes_t::iterator notes_it_t;
	///< multimap note const iterator type
	typedef notes_t::const_iterator notes_cst_it_t;
	///< note set type;
	typedef std::set<std::shared_ptr<Pattern>> virtual_patterns_t;
	///< note set iterator type;
	typedef virtual_patterns_t::iterator virtual_patterns_it_t;
	///< note set const iterator type;
	typedef virtual_patterns_t::const_iterator virtual_patterns_cst_it_t;

	/** allow iteration of all contained virtual patterns.*/
	std::set<std::shared_ptr<Pattern>>::iterator begin();
	std::set<std::shared_ptr<Pattern>>::iterator end();

	Pattern();
	Pattern( std::shared_ptr<Pattern> pOther );
	~Pattern();

	static std::shared_ptr<Pattern> from(
		std::shared_ptr<SoundLibraryInfo> pInfo,
		std::shared_ptr<SoundLibraryDatabase> pDB
	);

	/**
	 * load a pattern from a file
	 * \param sPatternPath the path to the file to load the pattern from
	 * \param bSilent Whether infos, warnings, and errors should
	 *   be logged.
	 */
	static std::shared_ptr<Pattern>
	load( const QString& sPatternPath, bool bSilent,
		  std::shared_ptr<SoundLibraryDatabase> pDB );
	/**
	 * load a pattern from an XMLNode
	 * \param node the XMLDode to read from
	 * \param sDrumkitName kit the pattern was created for (only used as
	 *   fallback).
	 * \param pDrumkit In case the PatternList is loaded as part of a song,
	 *   the current drumkit used to retrieve the types of all contained
	 *   notes.
	 * @param flags OR-ed combination of #Xml::Flag options.
	 * \param bSilent Whether infos, warnings, and errors should
	 *   be logged.
	 * \return a new Pattern instance
	 */
	static std::shared_ptr<Pattern> loadFrom(
		const XMLNode& node,
		const QString& sDrumkitName,
		std::shared_ptr<Drumkit> pDrumkit,
		Xml::Flag flags,
		bool bSilent,
		std::shared_ptr<SoundLibraryDatabase> pDB
	);
	/**
	 * save a pattern into an xml file
	 * \param sPatternPath the path to save the pattern into
	 * \param pDrumkit In case the #m_sDrumkitName should be overwritten, the
	 *   corresponding drumkit has to be passed in here.
	 * \param bSilent whever to log info and debug messages.
	 * \return true on success
	 */
	bool save(
		const QString& sPatternPath,
		std::shared_ptr<Drumkit> pDrumkit = nullptr,
		bool bSilent = false
	) const;

	/** Serialize the pattern to an in-memory XML buffer (the `.h2pattern`
	 * structure, no file). Mirrors save(); used to carry a pattern across the
	 * editor↔engine IPC split (ADR 0030). */
	QByteArray toXmlBuffer(
		std::shared_ptr<Drumkit> pDrumkit = nullptr,
		bool bSilent = false
	) const;
	/** Reconstruct a pattern from a buffer produced by toXmlBuffer(). @a pDrumkit
	 * / @a pDB provide the drumkit context to resolve instrument ids/types. */
	static std::shared_ptr<Pattern> fromXmlBuffer(
		const QByteArray& buffer,
		std::shared_ptr<Drumkit> pDrumkit,
		bool bSilent,
		std::shared_ptr<SoundLibraryDatabase> pDB
	);

	/** Stores a serialized version of the instance to the XML note @a
	 * pNote.
	 *
	 * @param node the XMLNode to feed
	 * @param id If set to a value other than #Instrument::EmptyId, it
	 *   is used to filter serialized notes by requiring a matching id.
	 * @param sType If set to a non-empty value, it is used to filter
	 *   serialized notess by requiring a matching type.
	 * @param nPitch If a valid one is provided, only those notes matching
	 *   this particular pitch will be stored.
	 * @param flags OR-ed combination of #Xml::Flag options.
	 * @param bSilent whever to log info and debug messages. */
	void saveTo(
		XMLNode& node,
		Instrument::Id id = Instrument::EmptyId,
		const Instrument::Type& sType = "",
		Note::Pitch pitch = Note::Pitch::Invalid,
		Xml::Flag flags = Xml::Flag::None,
		bool bSilent = false
	) const;

	const QString& getPath() const;
	void setPath( const QString& sPath );

	void setVersion( int nVersion );
	int getVersion() const;
	void setDrumkitName( const QString& sDrumkitName );
	const QString& getDrumkitName() const;
	void setAuthor( const QString& sAuthor );
	const QString& getAuthor() const;
	void setLicense( const License& sLicense );
	const License& getLicense() const;
	///< set the name of the pattern
	void setName( const QString& sName );
	///< get the name of the pattern
	const QString& getName() const;
	void setTags( const QStringList& tags );
	const QStringList& getTags() const;
	///< set the info of the pattern
	void setInfo( const QString& sInfo );
	///< get the info of the pattern
	const QString& getInfo() const;
	///< set the length of the pattern
	void setLength( int nLength );
	///< get the length of the pattern
	int getLength() const;
	///< set the denominator of the pattern
	void setDenominator( int nDenominator );
	///< get the denominator of the pattern
	int getDenominator() const;
	///< get the note multimap
	const notes_t* getNotes() const;
	///< get the virtual pattern set
	const virtual_patterns_t* getVirtualPatterns() const;
	///< get the flattened virtual pattern set
	const virtual_patterns_t* getFlattenedVirtualPatterns() const;

	bool getIsModified() const;
	void setIsModified( bool bIsModified );

	/** Get the numerator of the time signature entered in
	 * #PatternEditorPanel. Note that this quantity is a derived one based
	 * and the denominator and the pattern length. */
	float numerator() const;

	/**
	 * insert a new note within m_notes
	 * \param pNote the note to be inserted
	 */
	void insertNote( std::shared_ptr<Note> pNote );
	/**
	 * Search for all notes at a given index within #m_notes which correspond
	 * to the given arguments.
	 *
	 * \param nPosition the key of #m_notes to search in
	 * \param id the instrument ID the note should be associated with
	 * \param sType the instrument type the note should be associated with
	 * \return notes found or an empty vector.
	 */
	std::vector<std::shared_ptr<Note>> findNotes(
		int nPosition,
		Instrument::Id id,
		const Instrument::Type& sType
	) const;
	/**
	 * Positions from 0 up to #m_nLength, @a nStep ticks apart, at which
	 * there is no note @a isTarget holds for. Used to fill a row of the
	 * pattern editor.
	 *
	 * eturn ascending positions or an empty vector if @a nStep is not
	 *   positive. */
	std::vector<int> findFreePositions(
		int nStep,
		const std::function<bool( std::shared_ptr<Note> )>& isTarget
	) const;
	/**
	 * Search for a note at a given index within #m_notes which correspond
	 * to the given arguments. With key and octave provided, the note must
	 * be unique within the pattern. Hence, just a single note is returned.
	 *
	 * \param nPosition the key of #m_notes to search in
	 * \param id the instrument ID the note should be associated   with
	 * \param sType the instrument type the note should be associated with
	 * \param key the key that should be set to the note
	 * \param octave the octave that should be set to the note
	 *
	 * \return the note if found, 0 otherwise
	 */
	std::shared_ptr<Note> findNote(
		int nPosition,
		Instrument::Id id,
		const Instrument::Type& sType,
		Note::Key key,
		Note::Octave octave
	) const;
	std::shared_ptr<Note> findNote( Uuid noteUuid ) const;
	/**
	 * removes a given note from m_notes, it's not deleted
	 * \param pNote the note to be removed
	 */
	void removeNote( std::shared_ptr<Note> pNote );

	/**
	 * check if this pattern contains a note referencing the given instrument
	 * \param pInstr the instrument
	 */
	bool references( std::shared_ptr<Instrument> pInstr ) const;
	/**
	 * delete the notes referencing the given @a pInstr
	 * The function is thread safe (it locks the audio data while deleting
	 * notes)
	 */
	void purgeInstrument( std::shared_ptr<Instrument> pInstr );
	/** Erase all notes. */
	void clear();

	///< return true if m_virtualPatterns is empty
	bool virtualPatternsEmpty() const;
	///< clear m_virtualPatterns
	void virtualPatternsClear();
	/**
	 * add a pattern to m_virtualPatterns
	 * \param pattern the pattern to add
	 */
	void virtualPatternsAdd( std::shared_ptr<Pattern> pPattern );
	/**
	 * remove a pattern from virtual_pattern set, flattened virtual patterns
	 * have to be rebuilt
	 *                   */
	void virtualPatternsDel( std::shared_ptr<Pattern> pPattern );
	///< clear flattened_virtual_patterns
	void flattenedVirtualPatternsClear();
	/**
	 * compute virtual_pattern_transitive_closure_set based on
	 * virtual_pattern_transitive_closure_set
	 * virtual_pattern_transitive_closure_set must have been cleared before
	 * which is the case is called from
	 * PatternList::compute_flattened_virtual_patterns
	 */
	void flattenedVirtualPatternsCompute();
	/**
	 * Add content of m_flattenedVirtualPatterns into @a
	 * pPatternList.
	 *
	 * Companion function of removeFlattenedVirtualPatterns();
	 */
	void addFlattenedVirtualPatterns( std::shared_ptr<PatternList> pPatternList
	);
	/**
	 * Add content of m_flattenedVirtualPatterns into @a
	 * pPatternList.
	 *
	 * Companion function of addFlattenedVirtualPatterns();
	 */
	void removeFlattenedVirtualPatterns(
		std::shared_ptr<PatternList> pPatternList
	);

	int longestVirtualPatternLength() const;
	/**
	 * Whether the pattern holds at least one virtual pattern.
	 */
	bool isVirtual() const;

	void applyMissingTypes(
		std::shared_ptr<SoundLibraryDatabase> pDB,
		std::shared_ptr<Drumkit> pDrumkit = nullptr,
		bool bSilent = false
	);
	void mapToDrumkit(
		std::shared_ptr<Drumkit> pDrumkit,
		std::shared_ptr<Drumkit> pOldDrumkit = nullptr
	);

	/** Aggregates all types of the contained notes. */
	std::set<Instrument::Type> getAllTypes() const;
	std::vector<std::shared_ptr<Note>> getAllNotesOfType(
		const Instrument::Type& sType
	) const;

	/** Formatted string version for debugging purposes.
	 * \param sPrefix String prefix which will be added in front of
	 * every new line
	 * \param bShort Instead of the whole content of all classes
	 * stored as members just a single unique identifier will be
	 * displayed without line breaks.
	 *
	 * \return String presentation of current object.*/
	QString toQString( const QString& sPrefix = "", bool bShort = true )
		const override;

   private:
	/** Absolute path pointing to the underlying artifact.
	 *
	 * This one is only non-empty in case the pattern was loaded via a
	 * .h2pattern file and is used to based some "is modified" and "write
	 * back" semantics on.
	 *
	 * This member is not written to the .h2pattern. However, it is not a
	 * transient one either. It is stored in the corresponding .h2song file
	 * as a list <patternPaths> containing a node for each pattern in the
	 * pattern list of the song. Mapping between the list of pattern paths
	 * and the actual patterns is done by index within the corresponding
	 * list (as there is no other unique identifier of a pattern than its
	 * path). The overall song can be thought of the session the pattern was
	 * loaded in. */
	QString m_sPath;

	int m_nVersion;
	/** Name of the kit using which the pattern was written. This is mainly
	 * used for backward compatibility. */
	QString m_sDrumkitName;

	QString m_sAuthor;
	License m_license;

	/**
	 * Determines the accessible range or notes within the
	 * pattern.
	 *
	 * Notes are allow to be located at positions larger than
	 * #m_nLength. This can happen when programming a pattern and
	 * decreasing its length later on. Those notes will be stored in
	 * the associated .h2pattern and .h2song but won't be played back
	 * or exported into a MIDI file.
	 */
	int m_nLength;
	/** meter denominator of the pattern used in meter (eg 4/4) */
	int m_nDenominator;
	/** name of the pattern */
	QString m_sName;
	/** Various categories which can be used for filtering during online
	 * import. */
	QStringList m_tags;
	/** a description of the pattern */
	QString m_sInfo;
	/** multimap (hash with possible multiple values for one key) of note */
	notes_t m_notes;
	/** list of patterns directly referenced by this one */
	virtual_patterns_t m_virtualPatterns;
	/** complete list of virtual patterns */
	virtual_patterns_t m_flattenedVirtualPatterns;

	/** Used to indicate changes in the underlying XSD file. */
	static constexpr int nCurrentFormatVersion = 2;

	/** Transient member not written to file stating whether a loaded pattern
	 * was modified and should be saved to prevent a loss of data.
	 *
	 * Note that patterns not associated with files - a song's default or new
	 * ones - will not be marked modified. */
	bool m_bIsModified;
};

/** Iterate over all provided notes in an immutable way. */
#define FOREACH_NOTE_CST_IT_BEGIN_END( _notes, _it )                           \
	for ( Pattern::notes_cst_it_t _it = ( _notes )->begin();                   \
		  ( _it ) != ( _notes )->end(); ( _it )++ )

/** Iterate over all notes in column @a _bound in an immutable way. */
#define FOREACH_NOTE_CST_IT_BOUND_END( _notes, _it, _bound )                   \
	for ( Pattern::notes_cst_it_t _it = ( _notes )->lower_bound( ( _bound ) ); \
		  ( _it ) != ( _notes )->end() && ( _it )->first == ( _bound );        \
		  ( _it )++ )

/** Iterate over all provided notes in a mutable way. */
#define FOREACH_NOTE_IT_BEGIN_END( _notes, _it )                               \
	for ( Pattern::notes_it_t _it = ( _notes )->begin();                       \
		  ( _it ) != ( _notes )->end(); ( _it )++ )

/** Iterate over all notes in column @a _bound in a mutable way. */
#define FOREACH_NOTE_IT_BOUND_END( _notes, _it, _bound )                       \
	for ( Pattern::notes_it_t _it = ( _notes )->lower_bound( ( _bound ) );     \
		  ( _it ) != ( _notes )->end() && ( _it )->first == ( _bound );        \
		  ( _it )++ )

/** Iterate over all accessible notes between position 0 and length of
 * @a _pattern in an immutable way. */
#define FOREACH_NOTE_CST_IT_BEGIN_LENGTH( _notes, _it, _pattern )              \
	for ( Pattern::notes_cst_it_t _it = ( _notes )->begin();                   \
		  ( _it ) != ( _notes )->end() &&                                      \
		  ( _it )->first < ( _pattern )->getLength();                          \
		  ( _it )++ )

/** Iterate over all notes in column @a _bound in an immutable way if
 * it is contained in @a _pattern. */
#define FOREACH_NOTE_CST_IT_BOUND_LENGTH( _notes, _it, _bound, _pattern )      \
	for ( Pattern::notes_cst_it_t _it = ( _notes )->lower_bound( ( _bound ) ); \
		  ( _it ) != ( _notes )->end() && ( _it )->first == ( _bound ) &&      \
		  ( _it )->first < ( _pattern )->getLength();                          \
		  ( _it )++ )

/** Iterate over all accessible notes between position 0 and length of
 * @a _pattern in a mutable way. */
#define FOREACH_NOTE_IT_BEGIN_LENGTH( _notes, _it, _pattern )                  \
	for ( Pattern::notes_it_t _it = ( _notes )->begin();                       \
		  ( _it ) != ( _notes )->end() &&                                      \
		  ( _it )->first < ( _pattern )->getLength();                          \
		  ( _it )++ )

/** Iterate over all notes in column @a _bound in a mutable way if
 * it is contained in @a _pattern. */
#define FOREACH_NOTE_IT_BOUND_LENGTH( _notes, _it, _bound, _pattern )          \
	for ( Pattern::notes_it_t _it = ( _notes )->lower_bound( ( _bound ) );     \
		  ( _it ) != ( _notes )->end() && ( _it )->first == ( _bound ) &&      \
		  ( _it )->first < ( _pattern )->getLength();                          \
		  ( _it )++ )

// DEFINITIONS
inline const QString& Pattern::getPath() const
{
	return m_sPath;
}
inline void Pattern::setPath( const QString& sPath )
{
	m_sPath = sPath;
}
inline void Pattern::setVersion( int nVersion )
{
	m_nVersion = nVersion;
}
inline int Pattern::getVersion() const
{
	return m_nVersion;
}
inline void Pattern::setDrumkitName( const QString& sDrumkitName )
{
	m_sDrumkitName = sDrumkitName;
}
inline const QString& Pattern::getDrumkitName() const
{
	return m_sDrumkitName;
}
inline void Pattern::setAuthor( const QString& sAuthor )
{
	m_sAuthor = sAuthor;
}
inline const QString& Pattern::getAuthor() const
{
	return m_sAuthor;
}
inline void Pattern::setLicense( const License& license )
{
	m_license = license;
}
inline const License& Pattern::getLicense() const
{
	return m_license;
}
inline void Pattern::setName( const QString& name )
{
	m_sName = name;
}

inline const QString& Pattern::getName() const
{
	return m_sName;
}

inline void Pattern::setInfo( const QString& info )
{
	m_sInfo = info;
}

inline const QString& Pattern::getInfo() const
{
	return m_sInfo;
}

inline void Pattern::setTags( const QStringList& tags )
{
	m_tags = tags;
}

inline const QStringList& Pattern::getTags() const
{
	return m_tags;
}

inline void Pattern::setLength( int length )
{
	m_nLength = length;
}

inline int Pattern::getLength() const
{
	return m_nLength;
}

inline void Pattern::setDenominator( int denominator )
{
	m_nDenominator = denominator;
}

inline int Pattern::getDenominator() const
{
	return m_nDenominator;
}

inline const Pattern::notes_t* Pattern::getNotes() const
{
	return &m_notes;
}

inline const Pattern::virtual_patterns_t* Pattern::getVirtualPatterns() const
{
	return &m_virtualPatterns;
}

inline const Pattern::virtual_patterns_t* Pattern::getFlattenedVirtualPatterns(
) const
{
	return &m_flattenedVirtualPatterns;
}

inline bool Pattern::getIsModified() const {
	return m_bIsModified;
}

inline void Pattern::setIsModified( bool bIsModified ) {
	if ( ! m_sPath.isEmpty() && bIsModified != m_bIsModified ) {
		m_bIsModified = bIsModified;
	}
}

inline void Pattern::insertNote( std::shared_ptr<Note> pNote )
{
	if ( pNote != nullptr ) {
		m_notes.insert( std::make_pair( pNote->getPosition(), pNote ) );
	}
}

inline bool Pattern::virtualPatternsEmpty() const
{
	return m_virtualPatterns.empty();
}

inline void Pattern::virtualPatternsClear()
{
	m_virtualPatterns.clear();
}

inline void Pattern::virtualPatternsAdd( std::shared_ptr<Pattern> pPattern )
{
	m_virtualPatterns.insert( pPattern );
}

inline void Pattern::virtualPatternsDel( std::shared_ptr<Pattern> pPattern )
{
	// The set is ordered by pointer, but identity is decided by #Uuid (ADR
	// 0028); sameObject() short-circuits on the pointer, so this stays cheap.
	for ( virtual_patterns_cst_it_t it = m_virtualPatterns.begin();
		  it != m_virtualPatterns.end(); ++it ) {
		if ( sameObject( *it, pPattern ) ) {
			m_virtualPatterns.erase( it );
			return;
		}
	}
}

inline void Pattern::flattenedVirtualPatternsClear()
{
	m_flattenedVirtualPatterns.clear();
}

};	// namespace H2Core

#endif	// H2C_PATTERN_H

/* vim: set softtabstop=4 noexpandtab:  */
