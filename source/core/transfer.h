// Sends one project from console to console over a link that may lose, repeat or
// reorder packets. The receiver asks for the pieces it is still missing, so nothing
// needs to be acknowledged one by one. No 3DS dependencies.
#pragma once
#include "project.h"

struct Pipe { // both return at once; send() may refuse when busy
	virtual bool send(const void* data, int size) = 0;
	virtual int receive(void* data, int max) = 0; // 0 = nothing waiting
protected:
	~Pipe() = default;
};

class Transfer {
public:
	static constexpr int PIECE = 1024, PACKET = PIECE + 16, WINDOW = 6; // six pieces fit the console's receive buffer
	enum class Stage { Idle, Meeting, Ready, Moving, Done, Failed };

	bool offer(const Project& p, const char* me); // sender; false: not enough memory
	void ask(const char* me);                     // receiver
	void launch();                                // sender: off it goes
	void tick(Pipe& pipe);                        // once per frame
	void reset();

	Stage stage() const { return now; }
	float progress() const;
	const char* peer() const { return other; }
	const char* song() const { return title; }
	const char* artist() const { return author; }
	const uint8_t* data() const { return bytes; }
	size_t size() const { return total; }
	~Transfer() { reset(); }

private:
	enum Type : uint8_t { Hello, Offer, Want, Piece, Got };
	void put(Pipe& pipe, Type type, const void* body, int size);
	void handle(Pipe& pipe, Type type, const uint8_t* body, int size);
	void sendOffer(Pipe& pipe);
	void sendWant(Pipe& pipe);
	int pieces() const { return int((total + PIECE - 1) / PIECE); }
	bool has(int i) const { return arrived[i / 8] >> (i % 8) & 1; }

	Stage now = Stage::Idle;
	bool sender = false, launched = false;
	char mine[NAME_LEN + 1] = "", other[NAME_LEN + 1] = "", title[NAME_LEN + 1] = "", author[NAME_LEN + 1] = "";
	uint8_t* bytes = nullptr;
	size_t total = 0;
	int count = 0;                           // pieces arrived, or known to have arrived
	int sinceHeard = 0, sinceSaid = 0;       // frames
	uint8_t arrived[MAX_FILE_SIZE / PIECE / 8 + 1] = {};
	uint8_t asked[MAX_FILE_SIZE / PIECE / 8 + 1] = {}; // sender: pieces to send
};
