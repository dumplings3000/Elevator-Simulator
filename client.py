import socket
import sys
import threading

def receive_messages(sock):
    """ 持續監聽來自 Server 的回應與電梯狀態回饋 """
    while True:
        try:
            data = sock.recv(1024)
            if not data:
                print("\n[Disconnected] Server closed connection.")
                break
            print(f"\n[Server Response] {data.decode().strip()}")
            print("Enter request (e.g., '1 10' for source to target) or 'exit': ", end="", flush=True)
        except:
            break

def main():
    if len(sys.argv) != 3:
        print(f"Usage: python {sys.argv[0]} <server_ip> <port>")
        sys.exit(1)

    server_ip = sys.argv[1]
    port = int(sys.argv[2])

    client_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        client_sock.connect((server_ip, port))
        print(f"[Connected] Successfully connected to Elevator Server at {server_ip}:{port}")
    except Exception as e:
        print(f"[Connection Error] Could not connect to server: {e}")
        sys.exit(1)

    # 啟動獨立執行緒接收 Server 訊息
    recv_thread = threading.Thread(target=receive_messages, args=(client_sock,), daemon=True)
    recv_thread.start()

    print("=== Elevator Client Control Panel ===")
    print("Rules: Enter source floor and target floor separated by space (Range: 1-10)")
    print("Example: '1 10' (Go from floor 1 to floor 10)")
    print("Type 'exit' to quit.\n")

    while True:
        try:
            user_input = input("Enter request: ").strip()
            if user_input.lower() == 'exit':
                break
            
            if not user_input:
                continue

            # **Client 端防呆保護機制**
            parts = user_input.split()
            if len(parts) != 2:
                print("[-] Error: Please enter TWO numbers separated by a space (e.g., 1 10).")
                continue

            try:
                source = int(parts[0])
                target = int(parts[1])
            except ValueError:
                print("[-] Error: Inputs must be valid integers.")
                continue

            # 檢查範圍與是否同樓層
            if not (1 <= source <= 10 and 1 <= target <= 10):
                print("[-] Error: Floor numbers must be between 1 and 10.")
                continue
            if source == target:
                print("[-] Error: Source and target cannot be the same floor.")
                continue

            # 通過防呆後發送給 Server
            client_sock.sendall(f"{source} {target}\n".encode())

        except KeyboardInterrupt:
            print("\nExiting client...")
            break

    client_sock.close()

if __name__ == "__main__":
    main()