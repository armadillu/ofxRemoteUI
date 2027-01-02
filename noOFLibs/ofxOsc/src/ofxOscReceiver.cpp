/*
 
 Copyright (c) 2007-2009, Damian Stewart
 All rights reserved.
 
 Redistribution and use in source and binary forms, with or without
 modification, are permitted provided that the following conditions are met:
 * Redistributions of source code must retain the above copyright
 notice, this list of conditions and the following disclaimer.
 * Redistributions in binary form must reproduce the above copyright
 notice, this list of conditions and the following disclaimer in the
 documentation and/or other materials provided with the distribution.
 * Neither the name of the developer nor the
 names of its contributors may be used to endorse or promote products
 derived from this software without specific prior written permission.
 
 THIS SOFTWARE IS PROVIDED BY DAMIAN STEWART ''AS IS'' AND ANY
 EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 DISCLAIMED. IN NO EVENT SHALL DAMIAN STEWART BE LIABLE FOR ANY
 DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "ofxOscReceiver.h"

#include <iostream>

ofxOscReceiver::ofxOscReceiver() = default;

void ofxOscReceiver::setup(int listen_port)
{
	shutdown();
	listen_socket.reset(new UdpListeningReceiveSocket(
		IpEndpointName(IpEndpointName::ANY_ADDRESS, listen_port), this));
	listener = std::thread([this] {
		try {
			listen_socket->Run();
		} catch (const std::exception &error) {
			std::cerr << "OSC listener stopped: " << error.what() << std::endl;
		}
	});
}

void ofxOscReceiver::shutdown()
{
	if (listener.joinable()) {
		listen_socket->AsynchronousBreak();
		listener.join();
	}
	listen_socket.reset();
	std::lock_guard<std::mutex> lock(mutex);
	messages.clear();
}

ofxOscReceiver::~ofxOscReceiver()
{
	shutdown();
}

void ofxOscReceiver::ProcessMessage( const osc::ReceivedMessage &m, const IpEndpointName& remoteEndpoint )
{
	std::lock_guard<std::mutex> lock(mutex);
	messages.emplace_back();
	auto &ofMessage = messages.back();
	// set the address
	ofMessage.setAddress( m.AddressPattern() );

	// set the sender ip/host
	char endpoint_host[ IpEndpointName::ADDRESS_STRING_LENGTH ];
	remoteEndpoint.AddressAsString( endpoint_host );
	ofMessage.setRemoteEndpoint( endpoint_host, remoteEndpoint.port );

	// transfer the arguments
	for ( osc::ReceivedMessage::const_iterator arg = m.ArgumentsBegin();
		  arg != m.ArgumentsEnd();
		  ++arg )
	{
		if ( arg->IsInt32() )
			ofMessage.addIntArg( arg->AsInt32Unchecked() );
		else if ( arg->IsInt64() )
			ofMessage.addInt64Arg( arg->AsInt64Unchecked() );
		else if ( arg->IsFloat() )
			ofMessage.addFloatArg( arg->AsFloatUnchecked() );
		else if ( arg->IsString() )
			ofMessage.addStringArg( arg->AsStringUnchecked() );
		else
		{
			cout << "message argument is not int, float, or string" << endl;
		}
	}
}

bool ofxOscReceiver::hasWaitingMessages()
{
	std::lock_guard<std::mutex> lock(mutex);
	return !messages.empty();
}

bool ofxOscReceiver::getNextMessage(ofxOscMessage &message)
{
	std::lock_guard<std::mutex> lock(mutex);
	if (messages.empty()) return false;
	message.copy(messages.front());
	messages.pop_front();
	return true;
}
