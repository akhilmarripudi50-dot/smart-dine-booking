FROM gcc:13-bookworm
WORKDIR /app
COPY . .
RUN gcc -std=gnu11 -O2 -Wall -Wextra server.c -o smartdine
ENV PORT=8080
EXPOSE 8080
CMD ["./smartdine"]
