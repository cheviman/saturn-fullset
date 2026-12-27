/**
 *    Name:         document.h
 *    Description:  A model open in the editor (#1049): its file and satasset's options, what the conversion makes of it, and
 *                  what each of its faces is like. It needs no window: satmodel's command line and its tests drive it.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */
#pragma once

#include <string>
#include <vector>

#include "asset/model_run.h"
#include "draw.h"

namespace satmodel
{
	// What a face of the converted model is, for the editor's views.
	struct FaceKind
	{
		bool alone = false;       // a triangle no other made a quad with: a whole command for half the dots
		bool problem = false;     // a textured one the VDP1 can't draw, which stops satasset
		bool concave = false;     // in some frame its corners turn both ways: the VDP1's lines leave its outline
		bool twisted = false;     // in some frame its two halves are in planes farther apart than mesh_opt.c joins
		double twist = 0.0;       // the sine between them, the worst of the frames
	};

	class Document
	{
	public:
		Document() = default;
		~Document();
		Document(const Document&) = delete;
		Document& operator=(const Document&) = delete;

		// Reads and converts a model with options as satasset mesh takes them after the symbol. False when it can't be read;
		// messages() says why. A model that is read and can't be converted is open all the same, with its faces marked.
		bool open(const std::string& model, const std::vector<std::string>& options);
		// The same model with other options: what was decided and isn't saved stays, unless they name another decisions file.
		bool optionsSet(const std::vector<std::string>& options);
		// Converts it again, from its files and the decisions as they are here.
		bool convert();

		// The model's decisions (mesh_decide.h), as the text that goes into their file, <model>.decisions or --decisions'.
		// They are the file's until something is decided here, and the file isn't written but by save.
		const std::string& decisions() const { return this->_history.empty() ? this->_none : this->_history[this->_at]; }
		const std::string& decisionsPath() const { return this->_decisionsPath; }
		// Decides more, a line or some of the file's, and converts the model. False, with why, when one of them has no place in
		// the model or it can't be converted with them: all is then as it was.
		bool decide(const std::string& lines, std::string& error);
		// Takes the file's lines out, by their numbers.
		bool forget(const std::vector<int>& lines, std::string& error);
		bool canUndo() const { return this->_at > 0; }
		bool canRedo() const { return this->_at + 1 < this->_history.size(); }
		bool undo();
		bool redo();
		bool changed() const { return this->decisions() != this->_saved; }
		bool save(std::string& error);
		// The vertex of the decided model that stands for the place of one: the same for all that are together in every frame.
		int placeOf(int vertex) const { return this->_placeOf[static_cast<size_t>(vertex)]; }

		const std::string& path() const { return this->_path; }
		const std::vector<std::string>& options() const { return this->_options; }
		bool isOpen() const { return this->_run.read_done != 0; }
		bool converted() const { return this->_run.done != 0; }
		const ModelRun& run() const { return this->_run; }
		const std::string& messages() const { return this->_messages; }
		const std::vector<FaceKind>& kinds() const { return this->_kinds; }
		// What satasset estimates the model costs, as it is here (#1050); nullptr when it isn't converted.
		const MeshCost* cost() const { return this->_cost.frames ? &this->_cost : nullptr; }

		// satasset's own files, by the function its command line runs with the same arguments: messages says what it said.
		bool exportTo(const std::string& c, const std::string& h, const std::string& symbol, std::string& messages) const;
		// The file satasset mesh's --costs writes, of the model with its decisions as they are here.
		bool costsTo(const std::string& path, std::string& messages) const;
		// A symbol from the model's file name, as saturn_add_asset gives one.
		std::string symbol() const;

		// The faces that aren't on any dot of any frame, each in one picture: in the view as it is, or, everywhere, in the
		// view turned through directions all round the model.
		std::vector<bool> unseen(Vdp1& vdp1, const View& view, bool everywhere) const;

	private:
		void classify();
		void places();
		const char* asked() const;
		void optionsRead(const std::vector<std::string>& options);
		bool take(const std::string& text, int from, std::string& error);
		std::string _path, _decisionsPath, _saved, _none;
		std::vector<std::string> _history;       // the decisions' text after each step; _at is the one there is
		size_t _at = 0;
		bool _left = false;                      // --no-decisions
		std::vector<int> _placeOf;
		std::vector<std::string> _options;
		ModelRun _run{};
		MeshCost _cost{};
		std::string _messages, _errors;
		std::vector<FaceKind> _kinds;
	};
}
