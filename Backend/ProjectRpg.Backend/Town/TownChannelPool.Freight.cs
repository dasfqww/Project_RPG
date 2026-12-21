using System.Text.Json;

namespace ProjectRpg.Backend.Town;

internal sealed partial class TownChannelPool
{
    // The existing per-process, private seat directory is the trust boundary.
    // No player HTTP endpoint. Neither world nor region comes from a request.
    internal sealed class FreightRelay(TownChannelPool pool, FreightStore store, ILogger<FreightRelay> log)
        : BackgroundService
    {
        protected override async Task ExecuteAsync(CancellationToken ct)
        {
            if (!pool.Enabled) return;
            using var timer = new PeriodicTimer(TimeSpan.FromMilliseconds(400));
            while (await timer.WaitForNextTickAsync(ct))
            {
                Worker[] workers;
                lock (pool.gate)
                    workers = pool.workers.Where(w => w.Ready && w.Closing == null &&
                        w.Region is Region.Town or Region.Field && !w.Process.HasExited).ToArray();
                await Task.WhenAll(workers.GroupBy(w => w.World).Select(group => SyncAsync(group, ct)));
            }
        }

        private async Task SyncAsync(IGrouping<string, Worker> group, CancellationToken ct)
        {
            try
            {
                List<FreightOrder> orders = [];
                foreach (var worker in group.Where(w => w.Region == Region.Field))
                {
                    try
                    {
                        var file = new FileInfo(Path.Combine(worker.Directory, "freight.order"));
                        if (file.Exists && file.Length is > 0 and <= 1024 &&
                            JsonSerializer.Deserialize<FreightOrder>(File.ReadAllBytes(file.FullName)) is { } order)
                            orders.Add(order);
                    }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException or JsonException)
                    {
                        log.LogWarning("Freight input unavailable on {Port}", worker.Port);
                    }
                }

                // A rope report may shorten a deadline in the same batch as another channel's win.
                string snapshot = await store.SyncAsync(group.Key,
                    orders.OrderBy(o => o.Action == "rope" ? 0 : 1).ThenBy(o => o.At).ToArray(), ct);
                foreach (var worker in group)
                {
                    try
                    {
                        string target = Path.Combine(worker.Directory, "freight.state");
                        File.WriteAllText(target + ".new", snapshot);
                        File.Move(target + ".new", target, true);
                    }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException)
                    {
                        log.LogDebug("Freight delivery deferred on {Port}", worker.Port);
                    }
                }
            }
            catch (Exception e) when (!ct.IsCancellationRequested)
            {
                // Leave the field's original request in place until commit and acknowledgment.
                log.LogWarning("Freight sync deferred ({Kind})", e.GetType().Name);
            }
        }
    }
}
