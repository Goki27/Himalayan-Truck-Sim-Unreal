#!/bin/bash
# mcp_call.sh <toolset> <tool> [arguments json]  - one call to the live editor's MCP (127.0.0.1:8000) with curl; prints the answer (no Python)
URL=http://127.0.0.1:8000/mcp
H=(-H "Content-Type: application/json" -H "Accept: application/json, text/event-stream")
HDR=/d/HimalayanTruckSim_UE/scratch/mcp_call_hdr_$$.txt
curl -s -D $HDR -o /dev/null --max-time 20 "${H[@]}" -X POST $URL -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"mcp_call","version":"1.0"}}}'
SID=$(grep -i "^mcp-session-id" $HDR | tr -d '\r' | cut -d' ' -f2); rm -f $HDR
[ -z "$SID" ] && { echo "the editor MCP does not answer on $URL"; exit 3; }
curl -s --max-time 20 "${H[@]}" -H "Mcp-Session-Id: $SID" -X POST $URL -d '{"jsonrpc":"2.0","method":"notifications/initialized"}' > /dev/null
curl -s --max-time ${MCP_TIMEOUT:-60} "${H[@]}" -H "Mcp-Session-Id: $SID" -X POST $URL -d "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"call_tool\",\"arguments\":{\"toolset_name\":\"$1\",\"tool_name\":\"$2\",\"arguments\":${3:-{\}}}}}"
echo
